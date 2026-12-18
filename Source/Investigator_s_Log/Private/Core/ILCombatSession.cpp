#include "Core/ILCombatSession.h"

#include "Core/ILCombatSystem.h"

namespace
{
	/**
	 * 兼容旧字段映射：我方（含队友）统一记为 0，敌方记为 1..N。
	 * 新逻辑一律用 ActingSide + ActingIndexInSide，这里只为不破坏旧 UI。
	 */
	int32 MakeLegacyUnitIndex(EILCombatSide InSide, int32 InIndexInSide)
	{
		return (InSide == EILCombatSide::Ally) ? 0 : (InIndexInSide + 1);
	}
}

void UILCombatSession::Initialize(const TArray<FILCombatantDef>& InAllies, const TArray<FILCombatantDef>& InEnemies,
	const FRandomStream& InStream, int32 InCriticalSuccessMax, int32 InCriticalFailureMin)
{
	Allies = InAllies;
	Enemies = InEnemies;
	Stream = InStream;
	CriticalSuccessMax = InCriticalSuccessMax;
	CriticalFailureMin = InCriticalFailureMin;

	Phase = EILCombatPhase::NotStarted;
	ActingSide = EILCombatSide::Ally;
	ActingIndexInSide = INDEX_NONE;
	ActingGlobalIndex = INDEX_NONE;
	OrderCursor = INDEX_NONE;
	Turn = 0;
	bEscaped = false;
	bVictory = false;

	// 任一方缺位时不存在可结算的战斗，与旧 RunFullCombat 的退化分支保持一致
	bDegenerate = (Allies.Num() == 0 || Enemies.Num() == 0);

	AllyInitialHP.Reset();
	AllyInitialHP.Reserve(Allies.Num());
	for (const FILCombatantDef& Ally : Allies)
	{
		AllyInitialHP.Add(Ally.CurrentHP);
	}

	TurnOrder.Reset();
	Log.Reset();
	PendingEntries.Reset();
	DefendingAllyIndices.Reset();
}

bool UILCombatSession::BeginCombat()
{
	if (Phase != EILCombatPhase::NotStarted)
	{
		return false;
	}

	if (bDegenerate)
	{
		// 空阵容：直接终局，且不产生任何日志（旧实现同样只给失败结果）
		Phase = EILCombatPhase::Finished;
		return false;
	}

	// 先攻序：我方 0..A-1、敌方 A..A+N-1；初始顺序我方在前，
	// 稳定排序后同值 DEX 我方先动（COC 先攻规则）
	const int32 AllyCount = Allies.Num();
	TurnOrder.Reset();
	TurnOrder.Reserve(AllyCount + Enemies.Num());
	for (int32 Index = 0; Index < AllyCount; ++Index)
	{
		TurnOrder.Add(Index);
	}
	for (int32 Index = 0; Index < Enemies.Num(); ++Index)
	{
		TurnOrder.Add(AllyCount + Index);
	}

	TurnOrder.StableSort([this, AllyCount](int32 A, int32 B)
	{
		const int32 DexA = (A < AllyCount) ? Allies[A].DEX : Enemies[A - AllyCount].DEX;
		const int32 DexB = (B < AllyCount) ? Allies[B].DEX : Enemies[B - AllyCount].DEX;
		return DexA > DexB;
	});

	Turn = 1;
	OrderCursor = INDEX_NONE;
	AppendTurnHeader();
	AdvanceToNextActor();
	return true;
}

const FILCombatantDef* UILCombatSession::GetCombatant(EILCombatSide InSide, int32 InIndexInSide) const
{
	if (InSide == EILCombatSide::Ally)
	{
		return Allies.IsValidIndex(InIndexInSide) ? &Allies[InIndexInSide] : nullptr;
	}

	return Enemies.IsValidIndex(InIndexInSide) ? &Enemies[InIndexInSide] : nullptr;
}

TArray<int32> UILCombatSession::GetAliveEnemyIndices() const
{
	TArray<int32> OutIndices;
	OutIndices.Reserve(Enemies.Num());
	for (int32 Index = 0; Index < Enemies.Num(); ++Index)
	{
		if (Enemies[Index].CurrentHP > 0)
		{
			OutIndices.Add(Index);
		}
	}
	return OutIndices;
}

bool UILCombatSession::SubmitPlayerCommand(EILCombatCommand InCommand, int32 InTargetIndexInSide)
{
	if (Phase != EILCombatPhase::AwaitingPlayerCommand)
	{
		return false;
	}

	switch (InCommand)
	{
	case EILCombatCommand::Attack:
	{
		// 目标必须存在且存活：已倒下的敌人不能被选为攻击对象
		if (!Enemies.IsValidIndex(InTargetIndexInSide) || Enemies[InTargetIndexInSide].CurrentHP <= 0)
		{
			return false;
		}

		PerformAction(InTargetIndexInSide);
		return true;
	}

	case EILCombatCommand::Defend:
	{
		DefendingAllyIndices.Add(ActingIndexInSide);

		FILCombatLogEntry Entry;
		Entry.LogType = EILCombatLogType::AttackRoll;
		Entry.ActingSide = ActingSide;
		Entry.ActingIndexInSide = ActingIndexInSide;
		Entry.ActingUnitId = Allies.IsValidIndex(ActingIndexInSide) ? Allies[ActingIndexInSide].UnitId : NAME_None;
		Entry.ActingUnitIndex = MakeLegacyUnitIndex(ActingSide, ActingIndexInSide);
		Entry.TargetIndexInSide = INDEX_NONE;
		Entry.PlayerHPAfter = GetAliveAlliesTotalHP(Allies);
		Entry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
		CollectAllyHPSnapshot(Allies, Entry.AllyHPs);
		CollectEnemyHPSnapshot(Enemies, Entry.EnemyHPs);
		Entry.Message = FText::FromString(FString::Printf(
			TEXT("%s举起防御，专注躲避接下来的攻击"),
			Allies.IsValidIndex(ActingIndexInSide) ? *Allies[ActingIndexInSide].DisplayName.ToString() : TEXT("我方")));
		AddEntry(Entry);

		AdvanceToNextActor();
		return true;
	}

	case EILCombatCommand::Flee:
	{
		// 撤离判定：基础 50%，主角 DEX 每领先敌方平均 1 点 +3%，限制在 10%~90%
		int32 EnemyDexSum = 0;
		for (const FILCombatantDef& Enemy : Enemies)
		{
			EnemyDexSum += Enemy.DEX;
		}
		const int32 EnemyAvgDex = EnemyDexSum / FMath::Max(1, Enemies.Num());
		const int32 LeaderDex = Allies.IsValidIndex(0) ? Allies[0].DEX : 10;
		const int32 FleeChance = FMath::Clamp(50 + (LeaderDex - EnemyAvgDex) * 3, 10, 90);
		const int32 FleeRoll = RollD100(Stream);

		FILCombatLogEntry Entry;
		Entry.LogType = EILCombatLogType::AttackRoll;
		Entry.ActingSide = ActingSide;
		Entry.ActingIndexInSide = ActingIndexInSide;
		Entry.ActingUnitId = Allies.IsValidIndex(ActingIndexInSide) ? Allies[ActingIndexInSide].UnitId : NAME_None;
		Entry.ActingUnitIndex = MakeLegacyUnitIndex(ActingSide, ActingIndexInSide);
		Entry.TargetIndexInSide = INDEX_NONE;
		Entry.PlayerHPAfter = GetAliveAlliesTotalHP(Allies);
		Entry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
		CollectAllyHPSnapshot(Allies, Entry.AllyHPs);
		CollectEnemyHPSnapshot(Enemies, Entry.EnemyHPs);

		if (FleeRoll <= FleeChance)
		{
			Entry.Message = FText::FromString(FString::Printf(
				TEXT("撤离掷出 %d（需 ≤%d）——你们退入雾中"), FleeRoll, FleeChance));
			AddEntry(Entry);

			// 撤退成功不算战败，但要立刻收束战斗
			bEscaped = true;
			bVictory = false;
			FinishCombat();
		}
		else
		{
			Entry.Message = FText::FromString(FString::Printf(
				TEXT("撤离掷出 %d（需 ≤%d）——退路被堵死！"), FleeRoll, FleeChance));
			AddEntry(Entry);
			AdvanceToNextActor();
		}
		return true;
	}

	default:
		break;
	}

	return false;
}

bool UILCombatSession::SubmitPlayerSkill(EILCombatSkill InSkill, int32 InTargetIndexInSide)
{
	if (Phase != EILCombatPhase::AwaitingPlayerCommand || InSkill == EILCombatSkill::None)
	{
		return false;
	}

	if (!IsSkillReady(InSkill))
	{
		return false;
	}

	// 攻击类技能必须有存活目标；格挡姿态不需要目标
	if (InSkill != EILCombatSkill::GuardStance)
	{
		if (!Enemies.IsValidIndex(InTargetIndexInSide) || Enemies[InTargetIndexInSide].CurrentHP <= 0)
		{
			return false;
		}
	}

	// 记录冷却：到「当前回合 + 冷却回合数」才可再次使用
	PlayerSkillReadyTurn.Add(InSkill, Turn + GetSkillCooldownTurns(InSkill));

	PerformSkillAction(InSkill, InTargetIndexInSide);
	return true;
}

bool UILCombatSession::IsSkillReady(EILCombatSkill InSkill) const
{
	return GetSkillCooldownRemaining(InSkill) <= 0;
}

int32 UILCombatSession::GetSkillCooldownRemaining(EILCombatSkill InSkill) const
{
	if (InSkill == EILCombatSkill::None)
	{
		return 0;
	}

	const int32* ReadyTurn = PlayerSkillReadyTurn.Find(InSkill);
	if (ReadyTurn == nullptr)
	{
		return 0;
	}

	return FMath::Max(0, *ReadyTurn - Turn);
}

int32 UILCombatSession::GetSkillCooldownTurns(EILCombatSkill InSkill)
{
	switch (InSkill)
	{
	case EILCombatSkill::HeavyStrike:
		return 2;
	case EILCombatSkill::PreciseStrike:
		return 3;
	case EILCombatSkill::GuardStance:
		return 3;
	default:
		return 0;
	}
}

bool UILCombatSession::ExecuteAutoAction()
{
	if (Phase != EILCombatPhase::AwaitingEnemyAction)
	{
		return false;
	}

	// 队友与敌人共用同一条自动分支：各自按自身 TargetPriority 选目标，
	// 这样多队友场景下火力才会分散，敌人不会永远只打主角
	if (ActingSide == EILCombatSide::Ally)
	{
		if (!Allies.IsValidIndex(ActingIndexInSide))
		{
			AdvanceToNextActor();
			return true;
		}

		const int32 TargetIndex = PickTargetIndex(Enemies, Allies[ActingIndexInSide].TargetPriority, Stream);
		if (TargetIndex == INDEX_NONE)
		{
			AdvanceToNextActor();
			return true;
		}

		PerformAction(TargetIndex);
		return true;
	}

	if (!Enemies.IsValidIndex(ActingIndexInSide))
	{
		AdvanceToNextActor();
		return true;
	}

	const int32 TargetIndex = PickTargetIndex(Allies, Enemies[ActingIndexInSide].TargetPriority, Stream);
	if (TargetIndex == INDEX_NONE)
	{
		AdvanceToNextActor();
		return true;
	}

	PerformAction(TargetIndex);
	return true;
}

void UILCombatSession::ConsumePendingEntries(TArray<FILCombatLogEntry>& OutEntries)
{
	OutEntries.Reset();
	Swap(OutEntries, PendingEntries);
}

void UILCombatSession::RunToCompletion()
{
	if (Phase == EILCombatPhase::NotStarted)
	{
		BeginCombat();
	}

	while (!IsFinished())
	{
		if (Phase == EILCombatPhase::AwaitingPlayerCommand)
		{
			// 自动模式：主角同样按自身策略选目标；这一步消耗随机数，
			// 与旧 RunFullCombat 的调用次序必须完全一致，否则固定种子会漂移
			if (!Allies.IsValidIndex(ActingIndexInSide))
			{
				AdvanceToNextActor();
				continue;
			}

			const int32 TargetIndex = PickTargetIndex(Enemies, Allies[ActingIndexInSide].TargetPriority, Stream);
			if (TargetIndex == INDEX_NONE)
			{
				AdvanceToNextActor();
				continue;
			}

			if (!SubmitPlayerCommand(EILCombatCommand::Attack, TargetIndex))
			{
				AdvanceToNextActor();
			}
		}
		else if (Phase == EILCombatPhase::AwaitingEnemyAction)
		{
			if (!ExecuteAutoAction())
			{
				AdvanceToNextActor();
			}
		}
		else
		{
			break;
		}
	}
}

void UILCombatSession::FinalizeResult(FILCombatResult& OutResult) const
{
	OutResult = FILCombatResult();

	if (bDegenerate)
	{
		// 空阵容退化：与旧实现一致——只给失败结果，不填 AllyNetHpDeltas
		OutResult.bPlayerVictory = false;
		OutResult.PlayerNetHpDelta = 0;
		return;
	}

	OutResult.Log = Log;
	OutResult.bPlayerVictory = bVictory;
	OutResult.bPlayerEscaped = bEscaped;

	OutResult.AllyNetHpDeltas.Reserve(Allies.Num());
	for (int32 Index = 0; Index < Allies.Num(); ++Index)
	{
		const int32 InitialHP = AllyInitialHP.IsValidIndex(Index) ? AllyInitialHP[Index] : Allies[Index].CurrentHP;
		OutResult.AllyNetHpDeltas.Add(Allies[Index].CurrentHP - InitialHP);
	}

	OutResult.PlayerNetHpDelta = OutResult.AllyNetHpDeltas.Num() > 0 ? OutResult.AllyNetHpDeltas[0] : 0;
}

void UILCombatSession::PerformAction(int32 InTargetIndexInSide)
{
	FILCombatantDef* Attacker = GetCombatantByGlobalIndex(ActingGlobalIndex);
	if (Attacker == nullptr)
	{
		AdvanceToNextActor();
		return;
	}

	FILCombatantDef* Defender = nullptr;
	if (ActingSide == EILCombatSide::Ally)
	{
		if (!Enemies.IsValidIndex(InTargetIndexInSide))
		{
			AdvanceToNextActor();
			return;
		}
		Defender = &Enemies[InTargetIndexInSide];
	}
	else
	{
		if (!Allies.IsValidIndex(InTargetIndexInSide))
		{
			AdvanceToNextActor();
			return;
		}
		Defender = &Allies[InTargetIndexInSide];
	}

	// 记录动作前 HP：ExecuteOneAction 不回传数值，伤害量靠前后差推算
	const int32 DefenderHPBefore = Defender->CurrentHP;
	const int32 AttackerHPBefore = Attacker->CurrentHP;

	// 防御加成：仅当防守方是我方且声明过防御/格挡姿态时生效，判定后立刻还原，
	// 避免把临时加成永久写进结构体影响后续回合
	const bool bDefenderDefending = (ActingSide == EILCombatSide::Enemy)
		&& DefendingAllyIndices.Contains(InTargetIndexInSide);
	const int32 GuardBonus = (ActingSide == EILCombatSide::Enemy)
		? AllyGuardBonus.FindRef(InTargetIndexInSide) : 0;
	const int32 OriginalEvade = Defender->Evade;
	if (bDefenderDefending)
	{
		Defender->Evade += 20;
	}
	if (GuardBonus > 0)
	{
		Defender->Evade += GuardBonus;
	}

	FILCombatLogEntry Entry;
	UILCombatSystem::ExecuteOneAction(*Attacker, *Defender, Stream, Entry, CriticalSuccessMax, CriticalFailureMin);

	// 任一临时加成存在都要还原，否则会把加成永久留在结构体里
	if (bDefenderDefending || GuardBonus > 0)
	{
		Defender->Evade = OriginalEvade;
	}
	Entry.ActingIndexInSide = ActingIndexInSide;
	Entry.ActingUnitId = Attacker->UnitId;
	Entry.ActingUnitIndex = MakeLegacyUnitIndex(ActingSide, ActingIndexInSide);
	Entry.PlayerHPAfter = GetAliveAlliesTotalHP(Allies);
	Entry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
	CollectAllyHPSnapshot(Allies, Entry.AllyHPs);
	CollectEnemyHPSnapshot(Enemies, Entry.EnemyHPs);
	Entry.TargetIndexInSide = InTargetIndexInSide;

	if (Entry.LogType == EILCombatLogType::CriticalFail)
	{
		// 大失败是攻击方自伤，伤害落在自己身上
		Entry.DamageAmount = FMath::Max(0, AttackerHPBefore - Attacker->CurrentHP);
	}
	else
	{
		Entry.DamageAmount = FMath::Max(0, DefenderHPBefore - Defender->CurrentHP);
	}

	// ExecuteOneAction 不回传掷骰细节，大成功目前只能从文案判定；
	// 后续若给它加出参可替换此处，不影响外部契约
	Entry.bCritical = (Entry.LogType == EILCombatLogType::Damage)
		&& Entry.Message.ToString().Contains(TEXT("大成功"));

	AddEntry(Entry);

	if (EvaluateTermination())
	{
		FinishCombat();
		return;
	}

	AdvanceToNextActor();
}

void UILCombatSession::PerformSkillAction(EILCombatSkill InSkill, int32 InTargetIndexInSide)
{
	FILCombatantDef* Attacker = GetCombatantByGlobalIndex(ActingGlobalIndex);
	if (Attacker == nullptr)
	{
		AdvanceToNextActor();
		return;
	}

	const FString AttackerName = Attacker->DisplayName.ToString();

	FILCombatLogEntry Entry;
	Entry.LogType = EILCombatLogType::AttackRoll;
	Entry.ActingSide = ActingSide;
	Entry.ActingIndexInSide = ActingIndexInSide;
	Entry.ActingUnitId = Attacker->UnitId;
	Entry.ActingUnitIndex = MakeLegacyUnitIndex(ActingSide, ActingIndexInSide);
	Entry.SkillTag = InSkill;
	Entry.TargetIndexInSide = (InSkill == EILCombatSkill::GuardStance) ? INDEX_NONE : InTargetIndexInSide;

	// 格挡姿态：不做攻击判定，只给自己挂额外闪避，到自己下次行动时失效
	if (InSkill == EILCombatSkill::GuardStance)
	{
		AllyGuardBonus.FindOrAdd(ActingIndexInSide) += 25;
		Entry.Message = FText::FromString(FString::Printf(
			TEXT("%s摆出格挡姿态——接下来的攻击更难命中"), *AttackerName));
	}
	else
	{
		FILCombatantDef* Defender = nullptr;
		if (ActingSide == EILCombatSide::Ally)
		{
			if (!Enemies.IsValidIndex(InTargetIndexInSide))
			{
				AdvanceToNextActor();
				return;
			}
			Defender = &Enemies[InTargetIndexInSide];
		}
		else
		{
			if (!Allies.IsValidIndex(InTargetIndexInSide))
			{
				AdvanceToNextActor();
				return;
			}
			Defender = &Allies[InTargetIndexInSide];
		}

		const int32 DefenderHPBefore = Defender->CurrentHP;
		const FString DefenderName = Defender->DisplayName.ToString();

		// 目标的防御/格挡加成对技能同样生效，避免技能成为绕过防守的万能解
		const bool bDefenderDefending = (ActingSide == EILCombatSide::Enemy)
			&& DefendingAllyIndices.Contains(InTargetIndexInSide);
		const int32 GuardBonus = (ActingSide == EILCombatSide::Enemy)
			? AllyGuardBonus.FindRef(InTargetIndexInSide) : 0;
		const int32 OriginalEvade = Defender->Evade;
		if (bDefenderDefending)
		{
			Defender->Evade += 20;
		}
		if (GuardBonus > 0)
		{
			Defender->Evade += GuardBonus;
		}

		if (InSkill == EILCombatSkill::PreciseStrike)
		{
			// 精准一击：必中且无视闪避，伤害取武器上限 + 1d4
			const int32 Damage = FMath::Max(1, Attacker->DamageMax)
				+ static_cast<int32>(Stream.FRandRange(1, 4));
			Defender->CurrentHP = FMath::Max(0, Defender->CurrentHP - Damage);
			Entry.LogType = EILCombatLogType::Damage;
			Entry.Message = FText::FromString(FString::Printf(
				TEXT("%s使出精准一击——必中！%s受到 %d 点伤害"), *AttackerName, *DefenderName, Damage));
		}
		else
		{
			// 猛击：命中判定按格斗值的一半，命中后伤害更高（不享受大成功加伤）
			const int32 SkillTarget = FMath::Max(1, Attacker->CombatSkill / 2);
			const int32 Roll = RollD100(Stream);
			if (Roll <= SkillTarget)
			{
				const int32 BaseDamage = FMath::Max(1, (Attacker->DamageMin + Attacker->DamageMax) / 2);
				const int32 BonusDamage = static_cast<int32>(Stream.FRandRange(1, 8));
				const int32 Damage = BaseDamage + BonusDamage;
				Defender->CurrentHP = FMath::Max(0, Defender->CurrentHP - Damage);
				Entry.LogType = EILCombatLogType::Damage;
				Entry.Message = FText::FromString(FString::Printf(
					TEXT("%s使出猛击，掷出 %d（需 ≤%d）——命中！%s受到 %d 点伤害"),
					*AttackerName, Roll, SkillTarget, *DefenderName, Damage));
			}
			else
			{
				Entry.Message = FText::FromString(FString::Printf(
					TEXT("%s使出猛击，掷出 %d（需 ≤%d）——重心不稳，落空了"),
					*AttackerName, Roll, SkillTarget));
			}
		}

		// 任一临时加成存在都要还原，否则会把加成永久留在结构体里
		if (bDefenderDefending || GuardBonus > 0)
		{
			Defender->Evade = OriginalEvade;
		}

		Entry.DamageAmount = FMath::Max(0, DefenderHPBefore - Defender->CurrentHP);
	}

	Entry.PlayerHPAfter = GetAliveAlliesTotalHP(Allies);
	Entry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
	CollectAllyHPSnapshot(Allies, Entry.AllyHPs);
	CollectEnemyHPSnapshot(Enemies, Entry.EnemyHPs);

	AddEntry(Entry);

	if (EvaluateTermination())
	{
		FinishCombat();
		return;
	}

	AdvanceToNextActor();
}

void UILCombatSession::AdvanceToNextActor()
{
	if (Phase == EILCombatPhase::Finished)
	{
		return;
	}

	const int32 UnitCount = TurnOrder.Num();
	if (UnitCount == 0)
	{
		FinishCombat();
		return;
	}

	// 最多绕两圈必然能定位到存活单位或触到回合上限；
	// 上限只是防死循环的保险，正常战况一次循环即返回
	for (int32 Guard = 0; Guard < UnitCount * 2 + 2; ++Guard)
	{
		++OrderCursor;
		if (OrderCursor >= UnitCount)
		{
			OrderCursor = 0;
			++Turn;
			if (Turn > MaxTurns)
			{
				// 回合上限保险：极端闪避对拼时强制终局
				FinishCombat();
				return;
			}
			AppendTurnHeader();
		}

		const int32 GlobalIndex = TurnOrder[OrderCursor];
		FILCombatantDef* Actor = GetCombatantByGlobalIndex(GlobalIndex);
		if (Actor == nullptr || Actor->CurrentHP <= 0)
		{
			continue;
		}

		ActingGlobalIndex = GlobalIndex;
		if (GlobalIndex < Allies.Num())
		{
			ActingSide = EILCombatSide::Ally;
			ActingIndexInSide = GlobalIndex;
		}
		else
		{
			ActingSide = EILCombatSide::Enemy;
			ActingIndexInSide = GlobalIndex - Allies.Num();
		}

		// 防御与格挡姿态都只持续到自己下次行动前，轮到自己时立即失效
		if (ActingSide == EILCombatSide::Ally)
		{
			DefendingAllyIndices.Remove(ActingIndexInSide);
			AllyGuardBonus.Remove(ActingIndexInSide);
		}

		// 只有主角由玩家手动下达指令，队友与敌人走自动分支
		Phase = (ActingSide == EILCombatSide::Ally && ActingIndexInSide == 0)
			? EILCombatPhase::AwaitingPlayerCommand
			: EILCombatPhase::AwaitingEnemyAction;
		return;
	}

	FinishCombat();
}

void UILCombatSession::AppendTurnHeader()
{
	FILCombatLogEntry Entry;
	Entry.LogType = EILCombatLogType::TurnHeader;
	Entry.Message = FText::FromString(FString::Printf(TEXT("—— 第 %d 回合 ——"), Turn));
	Entry.PlayerHPAfter = GetAliveAlliesTotalHP(Allies);
	Entry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
	CollectAllyHPSnapshot(Allies, Entry.AllyHPs);
	CollectEnemyHPSnapshot(Enemies, Entry.EnemyHPs);
	AddEntry(Entry);
}

void UILCombatSession::FinishCombat()
{
	if (Phase == EILCombatPhase::Finished)
	{
		return;
	}

	Phase = EILCombatPhase::Finished;

	if (bDegenerate)
	{
		// 空阵容不产生终局条目（旧实现同样只有结果、没有日志）
		return;
	}

	if (!bEscaped)
	{
		// 胜负 = 我方尚有存活且敌全灭（回合上限耗尽按失败保险处理）
		bVictory = !AreAllAlliesDown(Allies) && AreAllEnemiesDown(Enemies);
	}

	// 失败文案区分「队长倒下」与「队友尽灭但队长还在」，避免语义错位
	const bool bLeaderDown = Allies.IsValidIndex(0) && (Allies[0].CurrentHP <= 0);

	FILCombatLogEntry EndEntry;
	EndEntry.LogType = EILCombatLogType::CombatEnd;
	if (bEscaped)
	{
		EndEntry.Message = FText::FromString(TEXT("你们退入雾中，撤出了这场遭遇……"));
	}
	else
	{
		EndEntry.Message = FText::FromString(bVictory
			? TEXT("敌人尽数倒下——你赢下了这场遭遇！")
			: (bLeaderDown ? TEXT("眼前一黑，你倒在了地上……") : TEXT("同伴们尽数倒下，你只能撤退……")));
	}
	EndEntry.PlayerHPAfter = GetAliveAlliesTotalHP(Allies);
	EndEntry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
	CollectAllyHPSnapshot(Allies, EndEntry.AllyHPs);
	CollectEnemyHPSnapshot(Enemies, EndEntry.EnemyHPs);
	AddEntry(EndEntry);
}

bool UILCombatSession::EvaluateTermination() const
{
	// 我方要全队倒下才判负（队长单独倒下由结算结果另行处理）
	return AreAllAlliesDown(Allies) || AreAllEnemiesDown(Enemies);
}

FILCombatantDef* UILCombatSession::GetCombatantByGlobalIndex(int32 InGlobalIndex)
{
	if (InGlobalIndex >= 0 && InGlobalIndex < Allies.Num())
	{
		return &Allies[InGlobalIndex];
	}

	const int32 EnemyIndex = InGlobalIndex - Allies.Num();
	if (Enemies.IsValidIndex(EnemyIndex))
	{
		return &Enemies[EnemyIndex];
	}

	return nullptr;
}

void UILCombatSession::AddEntry(const FILCombatLogEntry& InEntry)
{
	// 完整日志供 FinalizeResult 使用；待播队列供演出层逐条消费，两者独立累积
	Log.Add(InEntry);
	PendingEntries.Add(InEntry);
}

int32 UILCombatSession::PickTargetIndex(const TArray<FILCombatantDef>& InCandidates,
	EILTargetPriority InPriority, FRandomStream& InStream)
{
	TArray<int32> AliveIndices;
	AliveIndices.Reserve(InCandidates.Num());
	for (int32 Index = 0; Index < InCandidates.Num(); ++Index)
	{
		if (InCandidates[Index].CurrentHP > 0)
		{
			AliveIndices.Add(Index);
		}
	}

	if (AliveIndices.Num() == 0)
	{
		return INDEX_NONE;
	}

	switch (InPriority)
	{
	case EILTargetPriority::Random:
		// 随机：多队友场景下把火力分散开，队友才会真正挨打
		return AliveIndices[InStream.RandRange(0, AliveIndices.Num() - 1)];

	case EILTargetPriority::NearestToPlayer:
	case EILTargetPriority::LowestHPRatio:
	default:
	{
		// 优先残血：取 HP 百分比最低者（NearestToPlayer 暂沿用同一策略，威胁判断留后续扩展）
		int32 BestIndex = AliveIndices[0];
		float BestRatio = TNumericLimits<float>::Max();
		for (const int32 Index : AliveIndices)
		{
			const float Ratio = static_cast<float>(InCandidates[Index].CurrentHP)
				/ static_cast<float>(FMath::Max(1, InCandidates[Index].MaxHP));
			if (Ratio < BestRatio)
			{
				BestRatio = Ratio;
				BestIndex = Index;
			}
		}
		return BestIndex;
	}
	}
}

int32 UILCombatSession::GetAliveEnemiesTotalHP(const TArray<FILCombatantDef>& InEnemies)
{
	int32 Total = 0;
	for (const FILCombatantDef& Enemy : InEnemies)
	{
		if (Enemy.CurrentHP > 0)
		{
			Total += Enemy.CurrentHP;
		}
	}
	return Total;
}

int32 UILCombatSession::GetAliveAlliesTotalHP(const TArray<FILCombatantDef>& InAllies)
{
	int32 Total = 0;
	for (const FILCombatantDef& Ally : InAllies)
	{
		if (Ally.CurrentHP > 0)
		{
			Total += Ally.CurrentHP;
		}
	}
	return Total;
}

bool UILCombatSession::AreAllEnemiesDown(const TArray<FILCombatantDef>& InEnemies)
{
	for (const FILCombatantDef& Enemy : InEnemies)
	{
		if (Enemy.CurrentHP > 0)
		{
			return false;
		}
	}
	return true;
}

bool UILCombatSession::AreAllAlliesDown(const TArray<FILCombatantDef>& InAllies)
{
	for (const FILCombatantDef& Ally : InAllies)
	{
		if (Ally.CurrentHP > 0)
		{
			return false;
		}
	}
	return true;
}

void UILCombatSession::CollectAllyHPSnapshot(const TArray<FILCombatantDef>& InAllies, TArray<int32>& OutHPs)
{
	OutHPs.Reset(InAllies.Num());
	for (const FILCombatantDef& Ally : InAllies)
	{
		OutHPs.Add(Ally.CurrentHP);
	}
}

void UILCombatSession::CollectEnemyHPSnapshot(const TArray<FILCombatantDef>& InEnemies, TArray<int32>& OutHPs)
{
	OutHPs.Reset(InEnemies.Num());
	for (const FILCombatantDef& Enemy : InEnemies)
	{
		OutHPs.Add(Enemy.CurrentHP);
	}
}

int32 UILCombatSession::RollD100(FRandomStream& InStream)
{
	// FRandRange 双端含：与检定系统同款 1-100 取值
	return static_cast<int32>(InStream.FRandRange(1, 100));
}
