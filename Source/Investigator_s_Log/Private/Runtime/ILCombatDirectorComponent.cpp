#include "Runtime/ILCombatDirectorComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Blueprint/UserWidget.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/ILCombatSession.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Runtime/ILCombatCameraActor.h"
#include "Runtime/ILCombatCameraShake.h"
#include "Runtime/ILCombatProxyActor.h"
#include "Subsystems/ILDialogueRunner.h"
#include "TimerManager.h"
#include "UI/ILCombatCommandWidget.h"

UILCombatDirectorComponent::UILCombatDirectorComponent()
{
	// 演出完全由定时器串行推进，不需要逐帧 Tick
	PrimaryComponentTick.bCanEverTick = false;
}

void UILCombatDirectorComponent::BeginCombat(UILDialogueRunner* InRunner, UILCombatSession* InSession)
{
	if (InSession == nullptr)
	{
		return;
	}

	Session = InSession;
	Runner = InRunner;
	bCombatActive = true;
	bWaitingForPlayerInput = false;
	bHitFeedbackPlayed = false;
	PlaybackQueue.Reset();
	PlaybackCursor = 0;

	// 先让会话建立先攻序并产出首条回合头，再据此解析 Actor 与站位
	Session->BeginCombat();

	BuildBindings();
	StageAllUnits();
	SpawnOrReuseCamera();
	CreateHud();

	Pump();
}

void UILCombatDirectorComponent::RequestPlayerCommand(EILCombatCommand InCommand, int32 InTargetIndexInSide)
{
	if (!bCombatActive || !bWaitingForPlayerInput || Session == nullptr)
	{
		return;
	}

	bWaitingForPlayerInput = false;
	if (CommandWidget)
	{
		CommandWidget->SetCommandEnabled(false);
	}

	if (!Session->SubmitPlayerCommand(InCommand, InTargetIndexInSide))
	{
		// 指令被拒（目标已倒下等）：重新开放指令，不能吞掉玩家这一回合
		bWaitingForPlayerInput = true;
		if (CommandWidget)
		{
			CommandWidget->SetCommandEnabled(true);
		}
		return;
	}

	Pump();
}

void UILCombatDirectorComponent::RequestPlayerSkill(EILCombatSkill InSkill, int32 InTargetIndexInSide)
{
	if (!bCombatActive || !bWaitingForPlayerInput || Session == nullptr)
	{
		return;
	}

	bWaitingForPlayerInput = false;
	if (CommandWidget)
	{
		CommandWidget->SetCommandEnabled(false);
	}

	if (!Session->SubmitPlayerSkill(InSkill, InTargetIndexInSide))
	{
		// 技能被拒（冷却中 / 目标已倒下）：重新开放指令，不吞掉玩家这一回合
		bWaitingForPlayerInput = true;
		if (CommandWidget)
		{
			CommandWidget->SetCommandEnabled(true);
			RefreshSkillStates();
		}
		return;
	}

	Pump();
}

void UILCombatDirectorComponent::RefreshSkillStates()
{
	if (CommandWidget == nullptr || Session == nullptr)
	{
		return;
	}

	// 三个固定特技逐个推送：可用性 + 剩余冷却回合，按钮文案由 HUD 侧负责拼接
	CommandWidget->SetSkillState(EILCombatSkill::HeavyStrike,
		Session->IsSkillReady(EILCombatSkill::HeavyStrike),
		Session->GetSkillCooldownRemaining(EILCombatSkill::HeavyStrike));

	CommandWidget->SetSkillState(EILCombatSkill::PreciseStrike,
		Session->IsSkillReady(EILCombatSkill::PreciseStrike),
		Session->GetSkillCooldownRemaining(EILCombatSkill::PreciseStrike));

	CommandWidget->SetSkillState(EILCombatSkill::GuardStance,
		Session->IsSkillReady(EILCombatSkill::GuardStance),
		Session->GetSkillCooldownRemaining(EILCombatSkill::GuardStance));
}

void UILCombatDirectorComponent::HandleCombatHitNotify()
{
	if (!bCombatActive || bHitFeedbackPlayed)
	{
		return;
	}
	bHitFeedbackPlayed = true;

	// 命中帧只补一次更明显的冲击；数值早在指令下达瞬间算完，这里绝不重算
	if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
	{
		UILCombatCameraShake::Play(PC, HitShakeStrength, 0.3f);
	}
	if (IsValid(CombatCamera))
	{
		CombatCamera->AddImpactShake(8.f, 0.3f);
	}
}

void UILCombatDirectorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimerHandle);
		World->GetTimerManager().ClearTimer(ResultHoldTimerHandle);
	}

	if (IsValid(CombatCamera))
	{
		CombatCamera->Destroy();
		CombatCamera = nullptr;
	}
	if (CommandWidget)
	{
		CommandWidget->RemoveFromParent();
		CommandWidget = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void UILCombatDirectorComponent::BuildBindings()
{
	Bindings.Reset();
	if (Session == nullptr)
	{
		return;
	}

	FVector LeaderLocation = FVector::ZeroVector;
	FVector EnemyProbeLocation = FVector::ZeroVector;
	bool bHasLeaderLocation = false;
	bool bHasEnemyProbe = false;

	// lambda 里访问成员函数与成员变量，必须捕获 this
	auto AddBinding = [this, &LeaderLocation, &bHasLeaderLocation, &EnemyProbeLocation, &bHasEnemyProbe](
		EILCombatSide InSide, int32 InIndexInSide, const FILCombatantDef& InDef)
	{
		bool bSpawned = false;
		bool bAnchored = false;
		AActor* Actor = ResolveUnitActor(InDef, bSpawned, bAnchored);

		FILCombatActorBinding Binding;
		Binding.Actor = Actor;
		Binding.Proxy = bSpawned ? Cast<AILCombatProxyActor>(Actor) : nullptr;
		Binding.UnitId = InDef.UnitId;
		Binding.Side = InSide;
		Binding.IndexInSide = InIndexInSide;
		Binding.bSpawnedByCombat = bSpawned;
		Binding.bAnchored = bAnchored;

		if (IsValid(Actor))
		{
			Binding.OriginalTransform = Actor->GetActorTransform();

			if (InSide == EILCombatSide::Ally && InIndexInSide == 0)
			{
				LeaderLocation = Actor->GetActorLocation();
				bHasLeaderLocation = true;
			}
			// 只有关卡里真实存在的敌人才能当朝向探针：
			// 本场临时生成的替身 spawn 在世界原点，拿它算朝向会把镜头指向错误方向
			if (InSide == EILCombatSide::Enemy && !bHasEnemyProbe && !bSpawned)
			{
				EnemyProbeLocation = Actor->GetActorLocation();
				bHasEnemyProbe = true;
			}
		}

		Bindings.Add(Binding);
	};

	const TArray<FILCombatantDef>& Allies = Session->GetAllies();
	const TArray<FILCombatantDef>& Enemies = Session->GetEnemies();

	for (int32 Index = 0; Index < Allies.Num(); ++Index)
	{
		AddBinding(EILCombatSide::Ally, Index, Allies[Index]);
	}
	for (int32 Index = 0; Index < Enemies.Num(); ++Index)
	{
		AddBinding(EILCombatSide::Enemy, Index, Enemies[Index]);
	}

	// 朝向优先级：主角→真实敌人实体 → 玩家相机水平前向 → 主角自身朝向
	// 俯视角 Pawn 的 Yaw 常年固定、与战场方向无关，因此不能作为首选回退
	FacingDir = FVector::ZeroVector;
	if (bHasLeaderLocation && bHasEnemyProbe)
	{
		const FVector Delta = EnemyProbeLocation - LeaderLocation;
		if (!Delta.IsNearlyZero())
		{
			FacingDir = Delta.GetSafeNormal2D();
		}
	}

	if (FacingDir.IsNearlyZero() && bHasLeaderLocation)
	{
		// 玩家相机看到的「前方」才是战场应有的朝向
		if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
		{
			if (PC->PlayerCameraManager != nullptr)
			{
				const FRotator CameraRotation = PC->PlayerCameraManager->GetCameraRotation();
				FacingDir = FRotator(0.f, CameraRotation.Yaw, 0.f).Vector();
			}
		}
	}

	// 再退一步：主角自身朝向（方向未必理想，但至少可用）
	if (FacingDir.IsNearlyZero() && bHasLeaderLocation)
	{
		if (AActor* LeaderActor = FindBoundActor(EILCombatSide::Ally, 0))
		{
			FacingDir = FRotator(0.f, LeaderActor->GetActorRotation().Yaw, 0.f).Vector();
		}
	}

	// 最终兜底：后续布阵与取景都依赖这个方向，必须保证非零
	if (FacingDir.IsNearlyZero())
	{
		FacingDir = FVector::ForwardVector;
	}

	// 注意：这里只推导「主角 → 战场」的方向，绝不再叠加镜头偏移，
	// 否则站位会跟着转，敌人可能被摆到主角背后而看不见
	const FVector Base = bHasLeaderLocation ? LeaderLocation : FVector::ZeroVector;

	// 战斗中心：关卡里有真实敌人时取「主角与敌人的中点」，镜头才能同时框住双方；
	// 敌人留在原位后这一点尤其重要，否则镜头会一直对着主角前方而与敌人脱节
	if (bHasLeaderLocation && bHasEnemyProbe)
	{
		CombatCenter = (LeaderLocation + EnemyProbeLocation) * 0.5f;
	}
	else
	{
		CombatCenter = Base + FacingDir * CenterForwardOffset;
	}

	// 汇总每个单位的解析结果，Log 级别默认可见：
	// 排查「敌人看不见 / 站错位置 / 用了替身」时这是第一手信息
	for (const FILCombatActorBinding& Binding : Bindings)
	{
		const TCHAR* SourceText = TEXT("未解析");
		if (!Binding.bSpawnedByCombat)
		{
			SourceText = TEXT("真实关卡单位");
		}
		else if (Binding.bAnchored)
		{
			SourceText = TEXT("锚点替身");
		}
		else
		{
			SourceText = TEXT("阵型替身");
		}

		UE_LOG(LogTemp, Log, TEXT("[IL战斗] 单位 %s 侧=%s 来源=%s 位置=%s"),
			*Binding.UnitId.ToString(),
			(Binding.Side == EILCombatSide::Ally) ? TEXT("我方") : TEXT("敌方"),
			SourceText,
			Binding.Actor ? *Binding.Actor->GetActorLocation().ToString() : TEXT("空"));
	}
}

AActor* UILCombatDirectorComponent::ResolveUnitActor(const FILCombatantDef& InDef, bool& bOutSpawned, bool& bOutAnchored)
{
	bOutSpawned = false;
	bOutAnchored = false;

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return nullptr;
	}

	// 主角直接用当前 Pawn：它本来就在场上，任何名字/标签匹配都不该排到它前面。
	// 否则 UnitId="Player" 会命中 PlayerStart 这类名字带 Player 的非角色 Actor，
	// 一移动它的 Static 胶囊体就会报「移动性必须为可移动」。
	if (InDef.Side == EILCombatSide::Ally && InDef.UnitId == FName(TEXT("Player")))
	{
		if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
		{
			if (APawn* Pawn = PC->GetPawn())
			{
				UE_LOG(LogTemp, Verbose, TEXT("[IL战斗] 单位 %s 解析为当前 Pawn：%s"),
					*InDef.UnitId.ToString(), *Pawn->GetName());
				return Pawn;
			}
		}
	}

	// 只接受真正的角色实体：Pawn 或带骨架网格的 Actor；
	// PlayerStart / WorldSettings 这类场景辅助物一律排除，绝不能被当成参战单位移动
	auto IsCombatantLikeActor = [this](AActor* InCandidate) -> bool
	{
		if (InCandidate == nullptr || InCandidate == GetOwner())
		{
			return false;
		}
		if (InCandidate->IsA<APlayerStart>())
		{
			return false;
		}
		return InCandidate->IsA<APawn>()
			|| InCandidate->FindComponentByClass<USkeletalMeshComponent>() != nullptr;
	};

	if (!InDef.UnitId.IsNone())
	{
		// 1) 关卡中显式打了 UnitId 标签的角色 Actor（最精确，可在编辑器里手动指定）
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Candidate = *It;
			if (IsCombatantLikeActor(Candidate) && Candidate->ActorHasTag(InDef.UnitId))
			{
				UE_LOG(LogTemp, Verbose, TEXT("[IL战斗] 单位 %s 按标签解析为：%s"),
					*InDef.UnitId.ToString(), *Candidate->GetName());
				return Candidate;
			}
		}

		// 2) 名字里带 UnitId 的角色 Actor（BP_NPC_Thug_C_0 这类运行时命名）
		const FString UnitIdString = InDef.UnitId.ToString();

		// 遭遇表里的 UnitId 常带序号后缀（Thug_1），而关卡 Actor 名不带（BP_NPC_Thug_C_0），
		// 因此再准备一个剥离末尾 "_数字" 的基名用于兜底匹配
		FString BaseUnitIdString = UnitIdString;
		{
			int32 UnderscoreIndex = INDEX_NONE;
			if (UnitIdString.FindLastChar(TEXT('_'), UnderscoreIndex) && UnderscoreIndex > 0)
			{
				const FString Suffix = UnitIdString.Mid(UnderscoreIndex + 1);
				if (Suffix.Len() > 0 && Suffix.IsNumeric())
				{
					BaseUnitIdString = UnitIdString.Left(UnderscoreIndex);
				}
			}
		}

		// 2a) 完整 UnitId 包含匹配（最精确）
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Candidate = *It;
			if (IsCombatantLikeActor(Candidate) && Candidate->GetName().Contains(UnitIdString))
			{
				UE_LOG(LogTemp, Verbose, TEXT("[IL战斗] 单位 %s 按名字解析为：%s"),
					*InDef.UnitId.ToString(), *Candidate->GetName());
				return Candidate;
			}
		}

		// 2b) 基名包含匹配（Thug_1 → Thug，用于匹配 BP_NPC_Thug_C_0）
		if (BaseUnitIdString != UnitIdString && BaseUnitIdString.Len() >= 2)
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				AActor* Candidate = *It;
				if (IsCombatantLikeActor(Candidate) && Candidate->GetName().Contains(BaseUnitIdString))
				{
					UE_LOG(LogTemp, Verbose, TEXT("[IL战斗] 单位 %s 按基名 %s 解析为：%s"),
						*InDef.UnitId.ToString(), *BaseUnitIdString, *Candidate->GetName());
					return Candidate;
				}
			}
		}
	}

	// 3) 兜底：临时替身，保证演出始终有可视实体
	UE_LOG(LogTemp, Verbose, TEXT("[IL战斗] 单位 %s 在关卡中无对应角色，使用临时替身"),
		*InDef.UnitId.ToString());
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AILCombatProxyActor* Proxy = World->SpawnActor<AILCombatProxyActor>(
		AILCombatProxyActor::StaticClass(), FTransform::Identity, SpawnParams);
	if (Proxy != nullptr)
	{
		Proxy->SetupFromUnit(InDef);
		bOutSpawned = true;

		// 若关卡里放了同 Tag 的锚点（TargetPoint / 空 Actor），替身直接落在那里，
		// 之后 StageAllUnits 只负责转身，不再把它摆到阵型点
		if (AActor* Anchor = FindStagingAnchor(InDef.UnitId))
		{
			Proxy->SetActorLocation(Anchor->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			bOutAnchored = true;

			UE_LOG(LogTemp, Log, TEXT("[IL战斗] 单位 %s 的替身落位到锚点 %s"),
				*InDef.UnitId.ToString(), *Anchor->GetName());
		}
	}
	return Proxy;
}

AActor* UILCombatDirectorComponent::FindStagingAnchor(const FName& InUnitId) const
{
	if (InUnitId.IsNone())
	{
		return nullptr;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return nullptr;
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Candidate = *It;
		if (Candidate == nullptr || Candidate == GetOwner())
		{
			continue;
		}
		if (!Candidate->ActorHasTag(InUnitId))
		{
			continue;
		}

		// 角色实体由 ResolveUnitActor 负责匹配；这里只认「非角色」的纯锚点，
		// 因此 TargetPoint / 空 Actor 才能被当作站立点，而不会抢走真实 NPC 的匹配
		const bool bLooksLikeCombatant = Candidate->IsA<APawn>()
			|| Candidate->FindComponentByClass<USkeletalMeshComponent>() != nullptr;
		if (!bLooksLikeCombatant)
		{
			return Candidate;
		}
	}

	return nullptr;
}

void UILCombatDirectorComponent::StageAllUnits()
{
	if (Session == nullptr)
	{
		return;
	}

	// 阵线的「右」方向：从上方看是朝向的顺时针 90 度
	const FVector RightDir = FVector::CrossProduct(FVector::UpVector, FacingDir).GetSafeNormal();
	const FVector AllyCenter = GetSideCenter(EILCombatSide::Ally);
	const FVector EnemyCenter = GetSideCenter(EILCombatSide::Enemy);

	// 替身摆位用的地面高度：主角是 Pawn，原点在胶囊中心，
	// 直接沿用它会让替身整体浮空约一个胶囊半高，所以这里减去半高近似地面
	float StagingGroundZ = CombatCenter.Z;
	if (const APlayerController* OwnerPC = Cast<APlayerController>(GetOwner()))
	{
		if (const APawn* LeaderPawn = OwnerPC->GetPawn())
		{
			StagingGroundZ = LeaderPawn->GetActorLocation().Z - LeaderPawn->GetSimpleCollisionHalfHeight();
		}
	}

	for (FILCombatActorBinding& Binding : Bindings)
	{
		if (!IsValid(Binding.Actor))
		{
			continue;
		}

		// 主角 Pawn 身上挂着玩家相机，移动或旋转它会让整个画面跟着转/跳，
		// 因此主角一律留在原地，只摆布队友与敌人
		if (Binding.Side == EILCombatSide::Ally && Binding.IndexInSide == 0)
		{
			Binding.StagingLocation = Binding.Actor->GetActorLocation();
			Binding.StagingRotation = Binding.Actor->GetActorRotation();
			continue;
		}

		// 关卡里真实摆放的单位（NPC / 队友）保留原位与原始高度，只把 Yaw 转向对面阵线。
		// 之前统一 SetActorLocation 会用「主角的 Z」覆盖它们的 Z，导致浮空或陷地
		if (!Binding.bSpawnedByCombat)
		{
			const FVector CurrentLocation = Binding.Actor->GetActorLocation();

			// 对面目标：优先取对侧第一个有效单位的实际位置；拿不到就沿轴线前方兜底，
			// 避免 CurrentLocation 与目标重合时 Rotation() 得到零向量
			FVector FaceTargetLocation = CurrentLocation + FacingDir * 300.f;
			for (const FILCombatActorBinding& Other : Bindings)
			{
				if (Other.Side == Binding.Side || !IsValid(Other.Actor))
				{
					continue;
				}
				FaceTargetLocation = Other.Actor->GetActorLocation();
				break;
			}

			FRotator FaceRotation = (FaceTargetLocation - CurrentLocation).Rotation();
			FaceRotation.Pitch = 0.f;
			FaceRotation.Roll = 0.f;
			// 模型正面未必是 Actor 的 +X：统一应用朝向校正
			FaceRotation.Yaw += FacingYawOffset;

			Binding.StagingLocation = CurrentLocation;
			Binding.StagingRotation = FaceRotation;

			// 只转身不移动：位置与高度都保持关卡里的原始摆放
			Binding.Actor->SetActorRotation(FaceRotation);
			continue;
		}

		// 由锚点定位的替身：只转身，不再移动（用户在关卡里指定了站立点）
		if (Binding.bSpawnedByCombat && Binding.bAnchored)
		{
			const FVector CurrentLocation = Binding.Actor->GetActorLocation();

			FVector FaceTargetLocation = CurrentLocation + FacingDir * 300.f;
			for (const FILCombatActorBinding& Other : Bindings)
			{
				if (Other.Side == Binding.Side || !IsValid(Other.Actor))
				{
					continue;
				}
				FaceTargetLocation = Other.Actor->GetActorLocation();
				break;
			}

			FRotator FaceRotation = (FaceTargetLocation - CurrentLocation).Rotation();
			FaceRotation.Pitch = 0.f;
			FaceRotation.Roll = 0.f;
			// 替身的模型正面未必是 Actor 的 +X，转完身可能与玩家正面相反
			FaceRotation.Yaw += FacingYawOffset;

			Binding.StagingLocation = CurrentLocation;
			Binding.StagingRotation = FaceRotation;
			Binding.Actor->SetActorRotation(FaceRotation);
			continue;
		}

		const int32 Count = FMath::Max(1,
			(Binding.Side == EILCombatSide::Ally) ? Session->GetAllies().Num() : Session->GetEnemies().Num());
		const float LineOffset = (Binding.Side == EILCombatSide::Ally) ? AllyLineOffset : EnemyLineOffset;
		// 按人数居中排开：0 号在中间，两侧对称展开
		const float Lateral = (static_cast<float>(Binding.IndexInSide) - (Count - 1) * 0.5f) * SlotSpacing;

		// 替身落点：X/Y 沿阵型轴线展开，Z 用近似的平面高度，避免浮空或陷地
		const FVector StagingLocation = FVector(
			CombatCenter.X + FacingDir.X * LineOffset + RightDir.X * Lateral,
			CombatCenter.Y + FacingDir.Y * LineOffset + RightDir.Y * Lateral,
			StagingGroundZ);
		const FVector LookTarget = (Binding.Side == EILCombatSide::Ally) ? EnemyCenter : AllyCenter;

		Binding.StagingLocation = StagingLocation;
		Binding.StagingRotation = (LookTarget - StagingLocation).Rotation();
		Binding.StagingRotation.Pitch = 0.f;
		Binding.StagingRotation.Roll = 0.f;
		// 阵型替身与锚点替身共用同一套朝向校正
		Binding.StagingRotation.Yaw += FacingYawOffset;

		// 敌方落点打一条日志：以后「看不到敌人」时可直接对照坐标判断是站位问题还是视野问题
		if (Binding.Side == EILCombatSide::Enemy)
		{
			UE_LOG(LogTemp, Verbose, TEXT("[IL战斗] 敌方 %s 站位 %s"),
				*Binding.UnitId.ToString(), *StagingLocation.ToString());
		}

		Binding.Actor->SetActorLocation(StagingLocation, false, nullptr, ETeleportType::TeleportPhysics);
		Binding.Actor->SetActorRotation(Binding.StagingRotation);
	}
}

void UILCombatDirectorComponent::SpawnOrReuseCamera()
{
	if (CombatCameraClass == nullptr)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	if (!IsValid(CombatCamera))
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		CombatCamera = World->SpawnActor<AILCombatCameraActor>(CombatCameraClass, FTransform::Identity, SpawnParams);
	}

	if (!IsValid(CombatCamera))
	{
		return;
	}

	// 阵线宽度随参战人数增长，相机据此自动退远，保证双方都在画面里
	int32 MaxCount = 1;
	if (Session)
	{
		MaxCount = FMath::Max(Session->GetAllies().Num(), Session->GetEnemies().Num());
	}
	const float LineWidth = FMath::Max(0, MaxCount - 1) * SlotSpacing;

	// 取景方向按 CameraYawOffset 单独校正，站位方向不受影响
	CombatCamera->FrameShowdown(CombatCenter, GetCameraFacingDir(), LineWidth);

	if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
	{
		PC->SetViewTargetWithBlend(CombatCamera, 0.4f, VTBlend_EaseInOut, 2.f);
		// 记下已接管，结束阶段才需要归还视角
		bCameraTakenOver = true;
	}
}

void UILCombatDirectorComponent::CreateHud()
{
	if (CommandWidgetClass == nullptr)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (PC == nullptr)
	{
		return;
	}

	CommandWidget = CreateWidget<UILCombatCommandWidget>(PC, CommandWidgetClass);
	if (CommandWidget == nullptr)
	{
		return;
	}

	CommandWidget->AddToViewport(20);
	CommandWidget->ClearResult();
	CommandWidget->OnCommandChosen.BindUObject(this, &UILCombatDirectorComponent::RequestPlayerCommand);
	CommandWidget->OnSkillChosen.BindUObject(this, &UILCombatDirectorComponent::RequestPlayerSkill);
	CommandWidget->SetStatusText(BuildStatusText());
	CommandWidget->SetCommandEnabled(false);
	CommandWidget->SetSelectableTargets(
		Session ? Session->GetAliveEnemyIndices() : TArray<int32>(), BuildEnemyLabels());
	RefreshSkillStates();
}

void UILCombatDirectorComponent::Pump()
{
	if (!bCombatActive)
	{
		return;
	}

	// 队列空了才从会话取下一批，保证「先演完再算下一步」的节奏
	if (!PlaybackQueue.IsValidIndex(PlaybackCursor))
	{
		PlaybackQueue.Reset();
		PlaybackCursor = 0;
		if (Session)
		{
			Session->ConsumePendingEntries(PlaybackQueue);
		}
	}

	if (PlaybackQueue.IsValidIndex(PlaybackCursor))
	{
		PlayNextEntry();
		return;
	}

	if (Session == nullptr || Session->IsFinished())
	{
		EndCombat();
		return;
	}

	switch (Session->GetPhase())
	{
	case EILCombatPhase::AwaitingPlayerCommand:
	{
		bWaitingForPlayerInput = true;
		if (CommandWidget)
		{
			CommandWidget->SetSelectableTargets(Session->GetAliveEnemyIndices(), BuildEnemyLabels());
			CommandWidget->SetStatusText(BuildStatusText());
			CommandWidget->SetCommandEnabled(true);
			RefreshSkillStates();
		}
		break;
	}

	case EILCombatPhase::AwaitingEnemyAction:
	{
		bWaitingForPlayerInput = false;
		if (CommandWidget)
		{
			CommandWidget->SetCommandEnabled(false);
			CommandWidget->SetStatusText(BuildStatusText());
		}

		// 敌方可与队友共用这条自动分支；延迟给玩家看清「轮到谁了」
		UWorld* World = GetWorld();
		if (World)
		{
			FTimerDelegate AutoDelegate = FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (!bCombatActive || Session == nullptr)
				{
					return;
				}
				Session->ExecuteAutoAction();
				Pump();
			});
			World->GetTimerManager().SetTimer(StepTimerHandle, AutoDelegate, EnemyThinkDelay, false);
		}
		break;
	}

	case EILCombatPhase::Finished:
	default:
		EndCombat();
		break;
	}
}

void UILCombatDirectorComponent::PlayNextEntry()
{
	if (!bCombatActive || !PlaybackQueue.IsValidIndex(PlaybackCursor))
	{
		return;
	}

	PlayEntry(PlaybackQueue[PlaybackCursor]);
}

void UILCombatDirectorComponent::PlayEntry(const FILCombatLogEntry& InEntry)
{
	bHitFeedbackPlayed = false;
	ApplySnapshot(InEntry);

	if (CommandWidget && !InEntry.Message.IsEmpty())
	{
		CommandWidget->SetStatusText(InEntry.Message);
	}

	float Delay = ActionFallbackDuration * 0.6f;

	switch (InEntry.LogType)
	{
	case EILCombatLogType::TurnHeader:
		// 回合头只做文本切换，不演出动作
		Delay = TurnHeaderHoldDuration;
		if (CommandWidget)
		{
			CommandWidget->SetStatusText(BuildStatusText());
		}
		break;

	case EILCombatLogType::Damage:
	case EILCombatLogType::CriticalFail:
		PlayLungeAndImpact(InEntry);
		Delay = ActionFallbackDuration;
		break;

	case EILCombatLogType::AttackRoll:
	case EILCombatLogType::DodgeRoll:
		PlayLungeAndImpact(InEntry);
		Delay = ActionFallbackDuration * 0.6f;
		break;

	case EILCombatLogType::CombatEnd:
		if (IsValid(CombatCamera))
		{
			// 终局特写同样只受镜头偏移影响，不搬动任何角色
			CombatCamera->FrameCloseUp(CombatCenter, GetCameraFacingDir());
		}
		if (CommandWidget)
		{
			CommandWidget->SetCommandEnabled(false);
			CommandWidget->ShowResult(InEntry.Message);
		}
		Delay = 0.8f;
		break;

	default:
		break;
	}

	// 动画比默认节奏长时，等它播完再推进；没有蒙太奇则保持原节奏。
	// 只对真正有动作的日志生效，回合头与终局不该被动画拖住。
	const bool bHasActionAnimation = (InEntry.LogType == EILCombatLogType::Damage)
		|| (InEntry.LogType == EILCombatLogType::CriticalFail)
		|| (InEntry.LogType == EILCombatLogType::AttackRoll)
		|| (InEntry.LogType == EILCombatLogType::DodgeRoll);
	if (bHasActionAnimation)
	{
		if (UAnimMontage* ActionMontage = AttackMontages.FindRef(InEntry.ActingUnitId))
		{
			// 多留 0.1 秒让最后一帧有落点，避免刚好卡在播放尾端被切掉
			Delay = FMath::Max(Delay, ActionMontage->GetPlayLength() + 0.1f);
		}
		// 上限保护：万一配了超长蒙太奇，也不能把关卡节奏拖死
		Delay = FMath::Min(Delay, 3.0f);
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	FTimerDelegate NextDelegate = FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		++PlaybackCursor;
		Pump();
	});
	World->GetTimerManager().SetTimer(StepTimerHandle, NextDelegate, FMath::Max(Delay, 0.05f), false);
}

void UILCombatDirectorComponent::ApplySnapshot(const FILCombatLogEntry& InEntry)
{
	if (CommandWidget == nullptr)
	{
		// HUD 未创建（纯 3D 调试）时无需刷数值，演出照常进行
		return;
	}

	// 快照由会话在判定时写好，这里只负责显示；玩家不必读日志也能看出血量变化
	CommandWidget->SetTargetText(FText::FromString(FString::Printf(
		TEXT("我方 %d · 敌方 %d"), InEntry.PlayerHPAfter, InEntry.EnemyHPAfter)));
}

void UILCombatDirectorComponent::PlayLungeAndImpact(const FILCombatLogEntry& InEntry)
{
	AActor* Attacker = FindBoundActor(InEntry.ActingSide, InEntry.ActingIndexInSide);
	const EILCombatSide DefenderSide = (InEntry.ActingSide == EILCombatSide::Ally)
		? EILCombatSide::Enemy : EILCombatSide::Ally;
	AActor* Defender = (InEntry.TargetIndexInSide != INDEX_NONE)
		? FindBoundActor(DefenderSide, InEntry.TargetIndexInSide) : nullptr;

	if (Attacker == nullptr)
	{
		return;
	}

	const FVector TargetLocation = IsValid(Defender) ? Defender->GetActorLocation() : CombatCenter;

	// 过肩机位：让玩家看清是谁打谁
	if (IsValid(CombatCamera))
	{
		CombatCamera->FrameOverShoulder(Attacker->GetActorLocation(), TargetLocation);
	}

	// 攻击方：主角是玩家操控的 Pawn、身上挂着相机，旋转或前冲都会让画面甩动，
	// 因此主角原地不动，改由「受击方被击退」来提供打击感
	const FVector Away = (TargetLocation - Attacker->GetActorLocation()).GetSafeNormal2D();
	const APlayerController* OwnerPC = Cast<APlayerController>(GetOwner());
	const bool bAttackerIsPlayerPawn = (OwnerPC != nullptr) && (Attacker == OwnerPC->GetPawn());

	if (bAttackerIsPlayerPawn)
	{
		if (IsValid(Defender) && !Away.IsNearlyZero())
		{
			const FVector DefenderOrigin = Defender->GetActorLocation();
			Defender->SetActorLocation(DefenderOrigin + Away * KnockbackDistance, false, nullptr, ETeleportType::TeleportPhysics);

			if (UWorld* World = GetWorld())
			{
				FTimerHandle KnockbackHandle;
				FTimerDelegate KnockbackDelegate = FTimerDelegate::CreateWeakLambda(this, [this, Defender, DefenderOrigin]()
				{
					if (IsValid(Defender))
					{
						Defender->SetActorLocation(DefenderOrigin, false, nullptr, ETeleportType::TeleportPhysics);
					}
				});
				World->GetTimerManager().SetTimer(KnockbackHandle, KnockbackDelegate, LungeReturnDelay, false);
			}
		}
	}
	else
	{
		// 敌人与队友不是玩家 Pawn，保留原有的「转向 + 前冲」表现
		const FVector Origin = Attacker->GetActorLocation();
		if (!Away.IsNearlyZero())
		{
			FRotator AttackRotation = Away.Rotation();
			AttackRotation.Pitch = 0.f;
			AttackRotation.Roll = 0.f;
			// 站位与出手共用同一套朝向校正（主角 Pawn 不进这个分支）
			AttackRotation.Yaw += FacingYawOffset;
			Attacker->SetActorRotation(AttackRotation);
			Attacker->SetActorLocation(Origin + Away * LungeDistance, false, nullptr, ETeleportType::TeleportPhysics);

			if (UWorld* World = GetWorld())
			{
				FTimerHandle ReturnHandle;
				FTimerDelegate ReturnDelegate = FTimerDelegate::CreateWeakLambda(this, [this, Attacker, Origin]()
				{
					if (IsValid(Attacker))
					{
						Attacker->SetActorLocation(Origin, false, nullptr, ETeleportType::TeleportPhysics);
					}
				});
				World->GetTimerManager().SetTimer(ReturnHandle, ReturnDelegate, LungeReturnDelay, false);
			}
		}
	}

	// 攻击蒙太奇（没有就只靠位移，属正常降级路径）
	if (UAnimMontage* AttackMontage = AttackMontages.FindRef(InEntry.ActingUnitId))
	{
		UE_LOG(LogTemp, Log, TEXT("[IL战斗] 攻击动画：%s -> %s"),
			*InEntry.ActingUnitId.ToString(), *AttackMontage->GetName());
		if (AILCombatProxyActor* Proxy = Cast<AILCombatProxyActor>(Attacker))
		{
			Proxy->PlayCombatMontage(AttackMontage);
		}
		else if (USkeletalMeshComponent* Mesh = Attacker->FindComponentByClass<USkeletalMeshComponent>())
		{
			if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
			{
				AnimInstance->Montage_Play(AttackMontage, 1.f);
			}
		}
	}
	else
	{
		// 没配蒙太奇时主动暴露原因，别让玩家自己猜
		UE_LOG(LogTemp, Warning, TEXT("[IL战斗] 攻击动画缺失：AttackMontages 未配置单位 %s"),
			*InEntry.ActingUnitId.ToString());
	}

	// 受击方：按「受击者」的 UnitId 查表（此前误用攻击者的 UnitId，受击动画永远不生效）
	if (IsValid(Defender))
	{
		const FName DefenderUnitId = FindBoundUnitId(DefenderSide, InEntry.TargetIndexInSide);
		if (UAnimMontage* HitMontage = HitMontages.FindRef(DefenderUnitId))
		{
			UE_LOG(LogTemp, Log, TEXT("[IL战斗] 受击动画：%s -> %s"),
				*DefenderUnitId.ToString(), *HitMontage->GetName());
			if (AILCombatProxyActor* Proxy = Cast<AILCombatProxyActor>(Defender))
			{
				Proxy->PlayCombatMontage(HitMontage);
			}
			else if (USkeletalMeshComponent* Mesh = Defender->FindComponentByClass<USkeletalMeshComponent>())
			{
				if (UAnimInstance* AnimInstance = Mesh->GetAnimInstance())
				{
					AnimInstance->Montage_Play(HitMontage, 1.f);
				}
			}
		}
		else
		{
			// 受击未配蒙太奇时走缩放脉冲兜底，并留一条提示（Verbose，避免刷屏）
			UE_LOG(LogTemp, Verbose, TEXT("[IL战斗] 受击动画缺失：HitMontages 未配置单位 %s"),
				*DefenderUnitId.ToString());
			PlayHitReactOnActor(Defender, 1.f);
		}
	}

	// 命中比挥空震得更狠：伤害类动作给满强度，其余给四成
	const bool bSolidHit = (InEntry.LogType == EILCombatLogType::Damage)
		|| (InEntry.LogType == EILCombatLogType::CriticalFail);
	const float Strength = bSolidHit ? HitShakeStrength : HitShakeStrength * 0.4f;

	if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
	{
		UILCombatCameraShake::Play(PC, Strength, 0.25f);
	}
	if (IsValid(CombatCamera))
	{
		CombatCamera->AddImpactShake(bSolidHit ? 6.f : 3.f, 0.25f);
	}
}

void UILCombatDirectorComponent::PlayHitReactOnActor(AActor* InActor, float InStrength)
{
	if (!IsValid(InActor) || InStrength <= 0.f)
	{
		return;
	}

	// 优先缩放骨架网格：直接缩放整个 Pawn 会连带改变碰撞胶囊，可能把人挤进地形
	USceneComponent* TargetComponent = InActor->FindComponentByClass<USkeletalMeshComponent>();
	if (TargetComponent == nullptr)
	{
		TargetComponent = InActor->GetRootComponent();
	}
	if (TargetComponent == nullptr)
	{
		return;
	}

	const FVector OriginalScale = TargetComponent->GetRelativeScale3D();
	const float ClampedStrength = FMath::Clamp(InStrength, 0.f, 1.f);
	TargetComponent->SetRelativeScale3D(OriginalScale * (1.f + 0.08f * ClampedStrength));

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	// 0.12 秒后还原：与替身自带的 PlayHitReact 保持同一节奏，观感一致
	FTimerHandle RestoreHandle;
	FTimerDelegate RestoreDelegate = FTimerDelegate::CreateWeakLambda(this, [this, TargetComponent, OriginalScale]()
	{
		if (IsValid(TargetComponent))
		{
			TargetComponent->SetRelativeScale3D(OriginalScale);
		}
	});
	World->GetTimerManager().SetTimer(RestoreHandle, RestoreDelegate, 0.12f, false);
}

AActor* UILCombatDirectorComponent::FindBoundActor(EILCombatSide InSide, int32 InIndexInSide) const
{
	for (const FILCombatActorBinding& Binding : Bindings)
	{
		if (Binding.Side == InSide && Binding.IndexInSide == InIndexInSide)
		{
			return Binding.Actor.Get();
		}
	}
	return nullptr;
}

FName UILCombatDirectorComponent::FindBoundUnitId(EILCombatSide InSide, int32 InIndexInSide) const
{
	for (const FILCombatActorBinding& Binding : Bindings)
	{
		if (Binding.Side == InSide && Binding.IndexInSide == InIndexInSide)
		{
			return Binding.UnitId;
		}
	}
	return NAME_None;
}

FVector UILCombatDirectorComponent::GetSideCenter(EILCombatSide InSide) const
{
	const float LineOffset = (InSide == EILCombatSide::Ally) ? AllyLineOffset : EnemyLineOffset;
	return CombatCenter + FacingDir * LineOffset;
}

FVector UILCombatDirectorComponent::GetCameraFacingDir() const
{
	if (FMath::IsNearlyZero(CameraYawOffset))
	{
		return FacingDir;
	}

	const FRotator BaseDir = FacingDir.Rotation();
	return FRotator(0.f, BaseDir.Yaw + CameraYawOffset, 0.f).Vector();
}

FText UILCombatDirectorComponent::BuildStatusText() const
{
	if (Session == nullptr)
	{
		return FText::GetEmpty();
	}

	const FILCombatantDef* Acting = Session->GetCombatant(Session->GetActingSide(), Session->GetActingIndexInSide());
	const FString ActingName = Acting ? Acting->DisplayName.ToString() : FString(TEXT("——"));

	return FText::FromString(FString::Printf(
		TEXT("第 %d 回合 · %s 行动中"), Session->GetCurrentTurnNumber(), *ActingName));
}

FText UILCombatDirectorComponent::BuildResultText() const
{
	if (Session == nullptr)
	{
		return FText::GetEmpty();
	}

	FILCombatResult Result;
	Session->FinalizeResult(Result);

	if (Result.bPlayerEscaped)
	{
		return FText::FromString(TEXT("撤退成功"));
	}

	return FText::FromString(Result.bPlayerVictory ? TEXT("战斗胜利") : TEXT("战斗失败"));
}

TArray<FText> UILCombatDirectorComponent::BuildEnemyLabels() const
{
	TArray<FText> Labels;
	if (Session == nullptr)
	{
		return Labels;
	}

	for (const int32 EnemyIndex : Session->GetAliveEnemyIndices())
	{
		const FILCombatantDef* Enemy = Session->GetCombatant(EILCombatSide::Enemy, EnemyIndex);
		if (Enemy)
		{
			Labels.Add(FText::FromString(FString::Printf(TEXT("%s（HP %d/%d）"),
				*Enemy->DisplayName.ToString(), Enemy->CurrentHP, Enemy->MaxHP)));
		}
	}
	return Labels;
}

void UILCombatDirectorComponent::EndCombat()
{
	if (!bCombatActive)
	{
		return;
	}
	bCombatActive = false;
	bWaitingForPlayerInput = false;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimerHandle);
	}

	// 1) 只有真的接管过镜头才归还；从未接管时视角本来就在 Pawn 上，不需要再混合一次
	if (bCameraTakenOver)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
		{
			if (APawn* Pawn = PC->GetPawn())
			{
				PC->SetViewTargetWithBlend(Pawn, 0.4f, VTBlend_EaseInOut, 2.f);
			}
		}
		bCameraTakenOver = false;
	}

	// 2) 还原所有参战单位的原始变换（玩家摆放的 NPC 不能被他挪走）
	for (const FILCombatActorBinding& Binding : Bindings)
	{
		if (IsValid(Binding.Actor))
		{
			Binding.Actor->SetActorTransform(Binding.OriginalTransform);
		}
	}

	// 3) 销毁本次临时生成的替身与战斗相机
	for (const FILCombatActorBinding& Binding : Bindings)
	{
		if (Binding.bSpawnedByCombat && IsValid(Binding.Proxy))
		{
			Binding.Proxy->Destroy();
		}
	}
	Bindings.Reset();

	if (IsValid(CombatCamera))
	{
		CombatCamera->Destroy();
		CombatCamera = nullptr;
	}

	// 4) 结果文本先留在屏幕上，之后再交回对话流程，避免 HUD 与对话面板叠加
	if (CommandWidget)
	{
		CommandWidget->SetCommandEnabled(false);
		CommandWidget->ShowResult(BuildResultText());
	}

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	FTimerDelegate FinishDelegate = FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (CommandWidget)
		{
			CommandWidget->RemoveFromParent();
			CommandWidget = nullptr;
		}

		// 交回运行器：回写 HP（主角归零走昏迷链）→ 广播 OnCombatFinished → 进入胜负节点
		if (UILDialogueRunner* RunnerPtr = Runner.Get())
		{
			FILCombatResult Result;
			if (Session)
			{
				Session->FinalizeResult(Result);
			}
			RunnerPtr->ResolveCombatWith(Result);
		}
	});
	World->GetTimerManager().SetTimer(ResultHoldTimerHandle, FinishDelegate, ResultHoldDuration, false);
}

void UILCombatDirectorComponent::ClearTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimerHandle);
	}
}
