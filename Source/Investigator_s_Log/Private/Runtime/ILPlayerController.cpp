#include "Runtime/ILPlayerController.h"

#include "Blueprint/UserWidget.h"
#include "Data/ILDataTypes.h"
#include "Engine/Engine.h"
#include "Camera/PlayerCameraManager.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Runtime/ILCombatCameraShake.h"
#include "Runtime/ILGameInstance.h"
#include "Runtime/ILGameModeBase.h"
#include "Runtime/ILInteractionComponent.h"
#include "Runtime/ILTopDownPawn.h"
#include "Subsystems/ILDialogueRunner.h"
#include "Subsystems/ILGameSessionSubsystem.h"
#include "TimerManager.h"
#include "UI/ILCombatWidget.h"
#include "UI/ILDialogueWidget.h"
#include "UI/ILDiceRollWidget.h"
#include "UI/ILHUDWidget.h"
#include "UI/ILNarrationWidget.h"
#include "UI/ILResultWidget.h"

AILPlayerController::AILPlayerController()
{
	// 交互检测组件挂在控制器上，与 Pawn 解耦：任何 Pawn 都能复用同一套交互逻辑
	InteractionComponent = CreateDefaultSubobject<UILInteractionComponent>(TEXT("InteractionComponent"));
}

void AILPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// 俯视角点选交互依赖常显鼠标，并默认进入探索上下文
	SetShowMouseCursor(true);

	// UE5.8 兼容修复：引擎可能把 PlayerInput 创建为旧版 UPlayerInput（不路由 Enhanced 按键），
	// 强制替换为 EnhancedPlayerInput，否则 WASD/E 全部静默失效
	if (PlayerInput == nullptr || !PlayerInput->IsA<UEnhancedPlayerInput>())
	{
		PlayerInput = NewObject<UEnhancedPlayerInput>(this);
	}
	SwitchInputContext(FName(TEXT("Exploration")));

	InitSessionUI();

	// 开场淡入：非无缝 travel 重建 PC 后从黑变亮，兼作切关加载遮罩
	if (PlayerCameraManager)
	{
		PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.6f, FLinearColor::Black);
	}
}

void AILPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// Enhanced Input 绑定：交互键按下即触发
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		if (InteractAction != nullptr)
		{
			EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &AILPlayerController::OnInteractPressed);
		}
		if (SkipOrAdvanceAction != nullptr)
		{
			EnhancedInput->BindAction(SkipOrAdvanceAction, ETriggerEvent::Started, this, &AILPlayerController::OnSkipOrAdvancePressed);
		}
		if (JumpAction != nullptr)
		{
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &AILPlayerController::OnJumpPressed);
		}
	}

	// 调试键：F5 存档 / F9 读档（旧版 BindKey 与 EnhancedInput 共存，无需 IMC 映射）
	InputComponent->BindKey(EKeys::F5, IE_Pressed, this, &AILPlayerController::DebugSaveRun);
	InputComponent->BindKey(EKeys::F9, IE_Pressed, this, &AILPlayerController::DebugLoadRun);
}

void AILPlayerController::OnInteractPressed()
{
	if (InteractionComponent != nullptr)
	{
		InteractionComponent->TriggerInteract();
	}
}

void AILPlayerController::OnSkipOrAdvancePressed()
{
	// 对话推进键：动态取运行器（每关由 GameMode 重建），等待骰子/战斗期间由状态检查兜底
	const AILGameModeBase* GameMode = GetWorld() ? Cast<AILGameModeBase>(GetWorld()->GetAuthGameMode()) : nullptr;
	UILDialogueRunner* Runner = GameMode ? GameMode->GetDialogueRunner() : nullptr;
	const bool bCanAdvance = (Runner != nullptr && !Runner->IsWaitingForRoll() && !Runner->IsCombatPending());

	// 只有当前没有可推进的对话时，推进键才用于跳过旁白（避免码头旁白吞掉对话推进导致「对话卡住」）
	if (!bCanAdvance && NarrationWidget != nullptr && NarrationWidget->SkipCurrent())
	{
		return;
	}
	if (bCanAdvance)
	{
		Runner->Advance();
	}
}

void AILPlayerController::OnJumpPressed()
{
	// 探索态跳跃：转发给当前 Pawn（Jump 内部仅地面状态生效，空中重复触发自动忽略）
	if (AILTopDownPawn* TopDownPawn = Cast<AILTopDownPawn>(GetPawn()))
	{
		TopDownPawn->Jump();
	}
}

void AILPlayerController::HandleTeleportRequested(FName TargetTag)
{
	if (TargetTag.IsNone() == false)
	{
		// 防重入：清掉上一次未执行的转场定时器，避免多次黑屏叠加导致「黑屏后不亮」
		GetWorldTimerManager().ClearTimer(TeleportTimerHandle);

		// 转场前清空旁白字幕，避免旧场景字幕带进新位置
		ClearNarrations();
		// 转场必然脱离对话语境：先按对话自然结束收 UI、切回探索态
		EndDialoguePresentation();
		if (PlayerCameraManager)
		{
			// 黑屏淡入：0.5 秒渐变至全黑
			PlayerCameraManager->StartCameraFade(0.f, 1.f, 0.5f, FLinearColor::Black);
		}
		// 延时到全屏黑后再挪人，避免玩家看见瞬移
		FTimerDelegate TeleportDelegate;
		TeleportDelegate.BindUObject(this, &AILPlayerController::ExecuteTeleport, TargetTag);
		GetWorldTimerManager().SetTimer(TeleportTimerHandle, TeleportDelegate, 0.6f, false);
	}
}

void AILPlayerController::ExecuteTeleport(FName TargetTag)
{
	// 取场景中第一个带目标 Tag 的 Actor 作为传送落点；找不到则只完成淡出不挪人（Tag 配错的兜底）
	TArray<AActor*> Targets;
	UGameplayStatics::GetAllActorsWithTag(this, TargetTag, Targets);
	if (Targets.Num() > 0 && GetPawn() != nullptr)
	{
		const FTransform Dest = Targets[0]->GetActorTransform();
		GetPawn()->SetActorLocationAndRotation(
			Dest.GetLocation(), Dest.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);

		// 区域旁白约定：Teleport_<区域键> 的目标点到达后，播该区域入场旁白（如 Teleport_Dock → Dock）
		const FString TargetTagStr = TargetTag.ToString();
		if (TargetTagStr.StartsWith(TEXT("Teleport_")))
		{
			const FName RegionKey(*TargetTagStr.RightChop(9)); // "Teleport_" 长度 9
			if (AILGameModeBase* GM = GetWorld() ? Cast<AILGameModeBase>(GetWorld()->GetAuthGameMode()) : nullptr)
			{
				GM->RequestSceneNarrations(RegionKey);
			}
		}
	}
	if (PlayerCameraManager)
	{
		// 淡出变亮：0.6 秒回到正常画面
		PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.6f, FLinearColor::Black);
	}
}

void AILPlayerController::HandleDespawnRequested(FName ActorTag)
{
	if (ActorTag.IsNone() == false)
	{
		// 直接消失：按 Tag 全量销毁（用户选定的表现方式，无特效）；Tag 记账已在 Session 完成
		TArray<AActor*> Targets;
		UGameplayStatics::GetAllActorsWithTag(this, ActorTag, Targets);
		for (AActor* Target : Targets)
		{
			Target->Destroy();
		}
	}
}

void AILPlayerController::HandleLevelSwitchRequested(FName LevelName)
{
	if (LevelName.IsNone() == false)
	{
		// 切关前清空旁白字幕，避免旧场景字幕带进新关卡
		ClearNarrations();
		EndDialoguePresentation();
		if (PlayerCameraManager)
		{
			// 切关黑屏略长于转场（覆盖加载时间）
			PlayerCameraManager->StartCameraFade(0.f, 1.f, 0.8f, FLinearColor::Black);
		}
		FTimerHandle SwitchHandle;
		FTimerDelegate SwitchDelegate;
		SwitchDelegate.BindUObject(this, &AILPlayerController::ExecuteLevelSwitch, LevelName);
		GetWorldTimerManager().SetTimer(SwitchHandle, SwitchDelegate, 0.9f, false);
	}
}

void AILPlayerController::ExecuteLevelSwitch(FName LevelName)
{
	// 非无缝 travel：PC 与关卡 Actor 全部重建，跨关状态天然存于 GameInstance；
	// 新 PC 的 BeginPlay 开场淡入接棒变亮，兼作加载遮罩
	UGameplayStatics::OpenLevel(this, LevelName);
}

void AILPlayerController::EndDialoguePresentation()
{
	// 复用对话自然结束（广播 None）的既有收尾逻辑：收对话 UI + 探索态输入
	HandleDialogueNodeChanged(NAME_None);
}

void AILPlayerController::HandleSceneNarrationsRequested(const TArray<FText>& Lines)
{
	// 覆盖式请求：先取消尚未触发的延迟播放，避免上一场景的旁白在新场景弹出
	GetWorldTimerManager().ClearTimer(NarrationStartTimer);

	if (Lines.Num() == 0)
	{
		ClearNarrations();
		return;
	}

	PendingNarrations = Lines;
	// 延迟到黑屏淡入结束之后（开场 StartCameraFade 0.6s），视觉上接在转场完成之后
	GetWorldTimerManager().SetTimer(
		NarrationStartTimer, this, &AILPlayerController::StartPendingNarrations, NarrationStartDelay, false);
}

void AILPlayerController::StartPendingNarrations()
{
	if (NarrationWidget != nullptr && PendingNarrations.Num() > 0)
	{
		NarrationWidget->PlayLines(PendingNarrations);
	}
	PendingNarrations.Reset();
}

void AILPlayerController::ClearNarrations()
{
	GetWorldTimerManager().ClearTimer(NarrationStartTimer);
	PendingNarrations.Reset();
	if (NarrationWidget != nullptr)
	{
		NarrationWidget->StopAndClear();
	}
}

void AILPlayerController::DebugSaveRun()
{
	// 调试存档：结果直接打到屏幕，省去翻日志
	if (UILGameInstance* GameInst = Cast<UILGameInstance>(GetGameInstance()))
	{
		const bool bSaved = GameInst->SaveRun();
		GEngine->AddOnScreenDebugMessage(-1, 5.f, bSaved ? FColor::Green : FColor::Red,
			bSaved ? TEXT("[IL] F5 已保存周目") : TEXT("[IL] F5 保存失败（无 GameInstance 或写盘失败）"));
	}
}

void AILPlayerController::DebugLoadRun()
{
	// 调试读档：LoadRun 内部已恢复模型并广播刷新 HUD
	if (UILGameInstance* GameInst = Cast<UILGameInstance>(GetGameInstance()))
	{
		const bool bLoaded = GameInst->LoadRun();
		if (bLoaded)
		{
			// 读档可能换场景，清掉旧场景旁白字幕避免残留
			ClearNarrations();
		}
		GEngine->AddOnScreenDebugMessage(-1, 5.f, bLoaded ? FColor::Green : FColor::Red,
			bLoaded ? TEXT("[IL] F9 已读取周目，HUD 应已刷新") : TEXT("[IL] F9 无存档或版本不符"));
	}
}

void AILPlayerController::SwitchInputContext(FName ContextName)
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (LocalPlayer == nullptr)
	{
		return;
	}
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (InputSubsystem == nullptr)
	{
		return;
	}

	// 先清空全部上下文再按需添加，保证三态互斥且优先级恒定
	if (ExplorationContext != nullptr)
	{
		InputSubsystem->RemoveMappingContext(ExplorationContext);
	}
	if (DialogueContext != nullptr)
	{
		InputSubsystem->RemoveMappingContext(DialogueContext);
	}
	if (MenuContext != nullptr)
	{
		InputSubsystem->RemoveMappingContext(MenuContext);
	}

	UInputMappingContext* TargetContext = ExplorationContext;
	if (ContextName == TEXT("Dialogue"))
	{
		TargetContext = DialogueContext;
	}
	else if (ContextName == TEXT("Menu"))
	{
		TargetContext = MenuContext;
	}
	if (TargetContext != nullptr)
	{
		InputSubsystem->AddMappingContext(TargetContext, 0);
	}
}

void AILPlayerController::SetUIInputMode(bool bUIOnly)
{
	if (bUIOnly)
	{
		// 对话/结算态：改用 GameAndUI——Enhanced IMC 已切走（WASD 无效），
		// 但保留游戏侧旧版键绑定（F5/F9 存读档调试键在 UIOnly 下会被吞掉）
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
	}
	else
	{
		// Game+UI：探索态同时接收点击与 UI 悬停
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
	}
	SetShowMouseCursor(true);
}

void AILPlayerController::InitSessionUI()
{
	UILGameInstance* InvestigatorGI = Cast<UILGameInstance>(GetGameInstance());
	UILGameSessionSubsystem* Session = InvestigatorGI ? InvestigatorGI->GetSession() : nullptr;
	if (Session == nullptr || bSessionDelegatesBound)
	{
		return;
	}

	// 会话委托是 UI 的唯一驱动源：PC 只做中转，把事件翻译成各界面的显隐与刷新
	Session->OnDialogueNodeChanged.AddDynamic(this, &AILPlayerController::HandleDialogueNodeChanged);
	Session->OnDiceRollRequested.AddDynamic(this, &AILPlayerController::HandleDiceRollRequested);
	Session->OnRunFinished.AddDynamic(this, &AILPlayerController::HandleRunFinished);
	Session->OnDiceRollResolved.AddDynamic(this, &AILPlayerController::HandleDiceRollResolved);
	Session->OnCombatStarted.AddDynamic(this, &AILPlayerController::HandleCombatStarted);
	Session->OnCombatFinished.AddDynamic(this, &AILPlayerController::HandleCombatFinished);

	// 世界动作三委托：转场/剧情消失/切关（Runner 副作用请求 → PC 执行）
	Session->OnTeleportRequested.AddDynamic(this, &AILPlayerController::HandleTeleportRequested);
	Session->OnDespawnRequested.AddDynamic(this, &AILPlayerController::HandleDespawnRequested);
	Session->OnLevelSwitchRequested.AddDynamic(this, &AILPlayerController::HandleLevelSwitchRequested);

	// 场景旁白委托：GameMode 查表广播 → 本类延迟到黑屏淡入后播放（不切输入上下文）
	Session->OnSceneNarrationsRequested.AddDynamic(this, &AILPlayerController::HandleSceneNarrationsRequested);
	bSessionDelegatesBound = true;

	// 常驻 HUD 立即上屏；对话与骰子面板创建后先收起，由事件驱动显示
	if (HUDWidgetClass)
	{
		HUDWidget = CreateWidget<UILHUDWidget>(this, HUDWidgetClass);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport();
		}
	}
	if (DialogueWidgetClass)
	{
		DialogueWidget = CreateWidget<UILDialogueWidget>(this, DialogueWidgetClass);
		if (DialogueWidget)
		{
			DialogueWidget->AddToViewport();
			DialogueWidget->HideDialogue();
		}
	}
	if (DiceRollWidgetClass)
	{
		DiceRollWidget = CreateWidget<UILDiceRollWidget>(this, DiceRollWidgetClass);
		if (DiceRollWidget)
		{
			DiceRollWidget->AddToViewport();
			DiceRollWidget->HidePanel();
		}
	}
	if (CombatWidgetClass)
	{
		CombatWidget = CreateWidget<UILCombatWidget>(this, CombatWidgetClass);
		if (CombatWidget)
		{
			CombatWidget->AddToViewport();
			CombatWidget->HidePanel();
		}
	}

	// 旁白字幕：ZOrder 低于对话/骰子/战斗面板，高于 HUD，避免遮挡弹窗
	if (NarrationWidgetClass)
	{
		NarrationWidget = CreateWidget<UILNarrationWidget>(this, NarrationWidgetClass);
		if (NarrationWidget)
		{
			NarrationWidget->AddToViewport(5);
		}
	}
}

void AILPlayerController::HandleDialogueNodeChanged(FName NodeId)
{
	if (DialogueWidget == nullptr)
	{
		return;
	}

	// 运行器每关由 GameMode 重建，动态获取而非缓存，避免跨关悬挂
	const AILGameModeBase* GameMode = GetWorld() ? Cast<AILGameModeBase>(GetWorld()->GetAuthGameMode()) : nullptr;
	UILDialogueRunner* Runner = GameMode ? GameMode->GetDialogueRunner() : nullptr;

	// NodeId 为 None（对话收尾）或运行器缺失：收起界面并回到探索态输入
	if (NodeId.IsNone() || Runner == nullptr)
	{
		DialogueWidget->HideDialogue();
		SwitchInputContext(FName(TEXT("Exploration")));
		SetUIInputMode(false);
		return;
	}

	FILDialogueNode Node;
	if (!Runner->GetCurrentNode(Node))
	{
		return;
	}

	// 转场/切关节点：表现完全由 HandleTeleportRequested / HandleLevelSwitchRequested 负责，
	// 此处只维持「对话已结束」的收尾状态，避免对话框残留在新位置
	if (!Node.TeleportTargetTag.IsNone() || !Node.NextLevelName.IsNone())
	{
		DialogueWidget->HideDialogue();
		SwitchInputContext(FName(TEXT("Exploration")));
		SetUIInputMode(false);
		return;
	}

	DialogueWidget->ShowNode(Node, Runner);
	SwitchInputContext(FName(TEXT("Dialogue")));
	SetUIInputMode(true);
}

void AILPlayerController::HandleDiceRollRequested(const FILDiceRoll& Roll)
{
	if (DiceRollWidget == nullptr)
	{
		return;
	}

	// 检定必然由运行器发起，此处取运行器只为把「应用结果」的回调通道传给面板
	const AILGameModeBase* GameMode = GetWorld() ? Cast<AILGameModeBase>(GetWorld()->GetAuthGameMode()) : nullptr;
	UILDialogueRunner* Runner = GameMode ? GameMode->GetDialogueRunner() : nullptr;
	if (Runner == nullptr)
	{
		return;
	}

	DiceRollWidget->PlayRoll(Roll, Runner);
	if (DialogueWidget)
	{
		DialogueWidget->SetRollPending(true);
	}
}

void AILPlayerController::HandleRunFinished(FName EndingId)
{
	// 结算界面懒创建：正常流程一周目只出现一次
	if (ResultWidget == nullptr && ResultWidgetClass)
	{
		ResultWidget = CreateWidget<UILResultWidget>(this, ResultWidgetClass);
		if (ResultWidget)
		{
			ResultWidget->AddToViewport(10);
		}
	}
	if (ResultWidget)
	{
		ResultWidget->ShowResult(EndingId);
	}
	SetUIInputMode(true);
}

void AILPlayerController::HandleDiceRollResolved()
{
	// 解锁选项列表：与 HandleDiceRollRequested 里的 SetRollPending(true) 成对
	if (DialogueWidget)
	{
		DialogueWidget->SetRollPending(false);
	}
}

void AILPlayerController::HandleCombatStarted(FName EncounterId)
{
	if (CombatWidget == nullptr)
	{
		return;
	}

	// 运行器每关由 GameMode 重建，动态获取而非缓存（与 HandleDialogueNodeChanged 同款模式）
	const AILGameModeBase* GameMode = GetWorld() ? Cast<AILGameModeBase>(GetWorld()->GetAuthGameMode()) : nullptr;
	UILDialogueRunner* Runner = GameMode ? GameMode->GetDialogueRunner() : nullptr;
	if (Runner == nullptr || !Runner->IsCombatPending())
	{
		return;
	}

	// 切对话上下文（屏蔽 WASD），面板回放期间输入收敛
	SwitchInputContext(FName(TEXT("Dialogue")));
	SetUIInputMode(true);

	// 开战瞬间重震一次，给「被堵住去路」一个体感冲击
	UILCombatCameraShake::Play(this, 1.f, 0.45f);

	CombatWidget->PlayCombat(Runner);
}

void AILPlayerController::HandleCombatFinished()
{
	// 与 HandleCombatStarted 成对收尾：收面板交还输入；
	// 紧随其后的 OnDialogueNodeChanged 会按胜负节点内容重新接管对话 UI
	if (CombatWidget)
	{
		CombatWidget->HidePanel();
	}

	// 收场轻震一次，把「打完了」从纯文本回放里拉回到体感层面
	UILCombatCameraShake::Play(this, 0.35f, 0.2f);

	SwitchInputContext(FName(TEXT("Exploration")));
	SetUIInputMode(false);
}
