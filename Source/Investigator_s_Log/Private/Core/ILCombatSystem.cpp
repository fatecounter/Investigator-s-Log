#include "Core/ILCombatSystem.h"

namespace
{
	/**
	 * 采集各敌人当前 HP 快照写入日志条目。
	 * UI 需要逐条敌人血条，而 EnemyHPAfter 只有总和，故单独提供数组快照。
	 * @param Enemies 当前敌人列表（含已倒下者，其 HP 记为 0）
	 * @param OutHPs 输出数组，按敌人索引顺序重填
	 */
	void CollectEnemyHPSnapshot(const TArray<FILCombatantDef>& Enemies, TArray<int32>& OutHPs)
	{
		OutHPs.Reset(Enemies.Num());
		for (const FILCombatantDef& Enemy : Enemies)
		{
			OutHPs.Add(Enemy.CurrentHP);
		}
	}

	/**
	 * 采集各友方当前 HP 快照写入日志条目（索引 0 为主角）。
	 * UI 需要逐条友方血条，而 PlayerHPAfter 只有总和，故单独提供数组快照。
	 * @param Allies 当前我方列表（含已倒下者，其 HP 记为 0）
	 * @param OutHPs 输出数组，按我方索引顺序重填
	 */
	void CollectAllyHPSnapshot(const TArray<FILCombatantDef>& Allies, TArray<int32>& OutHPs)
	{
		OutHPs.Reset(Allies.Num());
		for (const FILCombatantDef& Ally : Allies)
		{
			OutHPs.Add(Ally.CurrentHP);
		}
	}

	/**
	 * 从候选阵容中按策略挑一个存活目标。
	 * 友方与敌方共用：各自读取自己的 TargetPriority，避免「敌人永远只打主角」。
	 * @param Candidates 候选阵容（只会选出 CurrentHP > 0 的单位）
	 * @param Priority   选择策略
	 * @param Stream     随机流（Random 策略使用）
	 * @return 命中目标的数组索引；无存活目标时返回 INDEX_NONE
	 */
	int32 PickTargetIndex(const TArray<FILCombatantDef>& Candidates, EILTargetPriority Priority, FRandomStream& Stream)
	{
		TArray<int32> AliveIndices;
		AliveIndices.Reserve(Candidates.Num());
		for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		{
			if (Candidates[Index].CurrentHP > 0)
			{
				AliveIndices.Add(Index);
			}
		}
		if (AliveIndices.Num() == 0)
		{
			return INDEX_NONE;
		}

		switch (Priority)
		{
		case EILTargetPriority::Random:
			// 随机：多队友场景下把火力分散开，队友才会真正挨打
			return AliveIndices[Stream.RandRange(0, AliveIndices.Num() - 1)];

		case EILTargetPriority::NearestToPlayer:
		case EILTargetPriority::LowestHPRatio:
		default:
		{
			// 优先残血：取 HP 百分比最低者（NearestToPlayer 暂沿用同一策略，威胁判断留后续扩展）
			int32 BestIndex = AliveIndices[0];
			float BestRatio = TNumericLimits<float>::Max();
			for (const int32 Index : AliveIndices)
			{
				const float Ratio = static_cast<float>(Candidates[Index].CurrentHP)
					/ static_cast<float>(FMath::Max(1, Candidates[Index].MaxHP));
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
}

// ---- 构造辅助 ----

FILCombatantDef UILCombatSystem::MakeCombatantFromModel(const FILPlayerModel& Model, const FText& DisplayName)
{
	FILCombatantDef Out;
	Out.Side = EILCombatSide::Ally;
	// 队友出手优先收割残血，避免多人抢同一个满血目标
	Out.TargetPriority = EILTargetPriority::LowestHPRatio;
	Out.UnitId = TEXT("Player");
	Out.DisplayName = DisplayName;
	Out.MaxHP = Model.Attributes.GetMaxHP();
	Out.CurrentHP = FMath::Clamp(Model.CurrentHP, 0, Out.MaxHP);
	Out.DEX = Model.Attributes.DEX;
	// COC 规则：闪避 = DEX×3，上限 90
	Out.Evade = FMath::Min(Model.Attributes.DEX * 3, 90);
	Out.CombatSkill = Model.Skills.GetSkill(EILSkill::Fighting);
	// 武器暂固定小刀 1d4（多身份武器差异留扩展点）
	Out.DamageMin = 1;
	Out.DamageMax = 4;
	return Out;
}

FILCombatantDef UILCombatSystem::MakeEnemy(const FILCombatantDef& Template)
{
	FILCombatantDef Out = Template;
	// 阵营强制为敌方，防止数据表模板配错阵营
	Out.Side = EILCombatSide::Enemy;
	// 防御数据表配漏：强制满血 + 闪避上限截断
	Out.CurrentHP = Out.MaxHP;
	Out.Evade = FMath::Min(Out.Evade, 90);
	return Out;
}

FILCombatantDef UILCombatSystem::MakeAllyFromPartyMember(const FILPartyMemberState& Member)
{
	FILCombatantDef Out;
	Out.Side = EILCombatSide::Ally;
	// 队友同样优先收割残血，避免多人抢同一个满血目标
	Out.TargetPriority = EILTargetPriority::LowestHPRatio;
	Out.UnitId = Member.MemberId;
	// 显示名缺失时退回标识，保证战斗日志不会出现空白名字
	Out.DisplayName = Member.DisplayName.IsEmpty()
		? FText::FromName(Member.MemberId)
		: Member.DisplayName;
	Out.MaxHP = FMath::Max(1, Member.MaxHP);
	Out.CurrentHP = FMath::Clamp(Member.CurrentHP, 0, Out.MaxHP);
	Out.DEX = Member.DEX;
	// COC 规则：闪避 = DEX×3，上限 90（与主角/敌人同一套截断）
	Out.Evade = FMath::Min(Member.Evade, 90);
	Out.CombatSkill = Member.CombatSkill;
	Out.DamageMin = Member.DamageMin;
	Out.DamageMax = Member.DamageMax;
	return Out;
}

// ---- 单步结算 ----

void UILCombatSystem::ExecuteOneAction(FILCombatantDef& Attacker, FILCombatantDef& Defender,
	FRandomStream& Stream, FILCombatLogEntry& OutEntry,
	int32 CriticalSuccessMax, int32 CriticalFailureMin)
{
	OutEntry = FILCombatLogEntry();
	OutEntry.ActingUnitIndex = -1; // 行动方阵营与索引由整场结算器回填

	const int32 AttackRoll = RollD100(Stream);
	const FString AttackerName = Attacker.DisplayName.ToString();
	const FString DefenderName = Defender.DisplayName.ToString();

	// 判定顺序与检定系统一致：大失败优先（96-100 恒触发，保证永远有失手可能）
	if (AttackRoll >= CriticalFailureMin)
	{
		// 大失败：武器脱手/误伤，攻击方自伤 1d3
		const int32 SelfDamage = static_cast<int32>(Stream.FRandRange(1, 3));
		Attacker.CurrentHP = FMath::Max(0, Attacker.CurrentHP - SelfDamage);
		OutEntry.LogType = EILCombatLogType::CriticalFail;
		OutEntry.Message = FText::FromString(FString::Printf(
			TEXT("%s掷出 %d——大失败！手一滑误伤了自己（自伤 %d）"),
			*AttackerName, AttackRoll, SelfDamage));
		return;
	}

	// 大成功（01-05）：必中且无视闪避，伤害额外 +1d6
	if (AttackRoll <= CriticalSuccessMax)
	{
		const int32 BaseDamage = static_cast<int32>(Stream.FRandRange(Attacker.DamageMin, Attacker.DamageMax));
		const int32 BonusDamage = static_cast<int32>(Stream.FRandRange(1, 6));
		const int32 Total = BaseDamage + BonusDamage;
		Defender.CurrentHP = FMath::Max(0, Defender.CurrentHP - Total);
		OutEntry.LogType = EILCombatLogType::Damage;
		OutEntry.Message = FText::FromString(FString::Printf(
			TEXT("%s掷出 %d——大成功！一击命中要害，%s受到 %d 点伤害（+%d 大成功加伤）"),
			*AttackerName, AttackRoll, *DefenderName, Total, BonusDamage));
		return;
	}

	// 常规命中判定：d100 ≤ 攻击技能值
	if (AttackRoll > Attacker.CombatSkill)
	{
		OutEntry.LogType = EILCombatLogType::AttackRoll;
		OutEntry.Message = FText::FromString(FString::Printf(
			TEXT("%s掷出 %d（需 ≤%d）——挥空了，%s毫发无损"),
			*AttackerName, AttackRoll, Attacker.CombatSkill, *DefenderName));
		return;
	}

	// 命中后闪避判定：d100 ≤ 防守方闪避值
	const int32 DodgeRoll = RollD100(Stream);
	if (DodgeRoll <= Defender.Evade)
	{
		OutEntry.LogType = EILCombatLogType::DodgeRoll;
		OutEntry.Message = FText::FromString(FString::Printf(
			TEXT("%s掷出 %d命中！但%s闪避掷出 %d（≤%d）——侧身躲开了"),
			*AttackerName, AttackRoll, *DefenderName, DodgeRoll, Defender.Evade));
		return;
	}

	// 命中且未闪避：结算武器伤害骰
	const int32 Damage = static_cast<int32>(Stream.FRandRange(Attacker.DamageMin, Attacker.DamageMax));
	Defender.CurrentHP = FMath::Max(0, Defender.CurrentHP - Damage);
	OutEntry.LogType = EILCombatLogType::Damage;
	OutEntry.Message = FText::FromString(FString::Printf(
		TEXT("%s掷出 %d命中！%s闪避失败（掷出 %d，需 ≤%d），受到 %d 点伤害"),
		*AttackerName, AttackRoll, *DefenderName, DodgeRoll, Defender.Evade, Damage));
}

// ---- 整场结算 ----

void UILCombatSystem::RunFullCombat(TArray<FILCombatantDef> Allies, TArray<FILCombatantDef> Enemies,
	FRandomStream& Stream, FILCombatResult& OutResult,
	int32 CriticalSuccessMax, int32 CriticalFailureMin)
{
	OutResult = FILCombatResult();

	// 防御：一方缺位时不存在可结算的战斗，直接给出失败结果
	if (Allies.Num() == 0 || Enemies.Num() == 0)
	{
		OutResult.bPlayerVictory = false;
		OutResult.PlayerNetHpDelta = 0;
		return;
	}

	const int32 AllyCount = Allies.Num();
	constexpr int32 MaxTurns = 50; // 回合上限保险：极端闪避对拼时强制终局

	// 初始 HP 快照：结算完成后按索引回算净变化
	TArray<int32> AllyInitialHP;
	AllyInitialHP.Reserve(AllyCount);
	for (const FILCombatantDef& Ally : Allies)
	{
		AllyInitialHP.Add(Ally.CurrentHP);
	}

	// 行动索引表：我方 0..A-1、敌方 A..A+N-1；稳定排序按 DEX 降序，
	// 初始顺序我方在前 → 同值 DEX 我方先动（COC 先攻规则）
	TArray<int32> Order;
	Order.Reserve(AllyCount + Enemies.Num());
	for (int32 Index = 0; Index < AllyCount; ++Index)
	{
		Order.Add(Index);
	}
	for (int32 Index = 0; Index < Enemies.Num(); ++Index)
	{
		Order.Add(AllyCount + Index);
	}
	const auto GetDEX = [&Allies, &Enemies, AllyCount](int32 UnitIndex) -> int32
	{
		return (UnitIndex < AllyCount) ? Allies[UnitIndex].DEX : Enemies[UnitIndex - AllyCount].DEX;
	};
	Order.StableSort([&GetDEX](int32 A, int32 B)
	{
		return GetDEX(A) > GetDEX(B);
	});

	// 首条：回合头 + 初始 HP 快照（UI 血条分母由此确定）
	auto AppendTurnHeader = [&Allies, &Enemies, &OutResult](int32 TurnNo)
	{
		FILCombatLogEntry Entry;
		Entry.LogType = EILCombatLogType::TurnHeader;
		Entry.Message = FText::FromString(FString::Printf(TEXT("—— 第 %d 回合 ——"), TurnNo));
		Entry.PlayerHPAfter = GetAliveAlliesTotalHP(Allies);
		Entry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
		CollectAllyHPSnapshot(Allies, Entry.AllyHPs);
		CollectEnemyHPSnapshot(Enemies, Entry.EnemyHPs);
		OutResult.Log.Add(MoveTemp(Entry));
	};
	AppendTurnHeader(1);

	// 战斗主循环
	int32 Turn = 1;
	bool bEnded = false;
	while (!bEnded && Turn <= MaxTurns)
	{
		for (const int32 UnitIndex : Order)
		{
			FILCombatantDef* Attacker = nullptr;
			FILCombatantDef* Defender = nullptr;
			EILCombatSide ActingSide = EILCombatSide::Enemy;
			int32 ActingIndexInSide = 0;

			if (UnitIndex < AllyCount)
			{
				// 我方（主角或队友）行动：从存活敌人中按各自策略选目标
				ActingSide = EILCombatSide::Ally;
				ActingIndexInSide = UnitIndex;
				FILCombatantDef& Ally = Allies[UnitIndex];
				if (Ally.CurrentHP <= 0)
				{
					continue;
				}
				const int32 TargetIndex = PickTargetIndex(Enemies, Ally.TargetPriority, Stream);
				if (TargetIndex == INDEX_NONE)
				{
					continue;
				}
				Attacker = &Ally;
				Defender = &Enemies[TargetIndex];
			}
			else
			{
				// 敌人行动：从存活友方中按策略选目标（默认随机，队友才有存在感）
				const int32 EnemyIndex = UnitIndex - AllyCount;
				ActingSide = EILCombatSide::Enemy;
				ActingIndexInSide = EnemyIndex;
				FILCombatantDef& Enemy = Enemies[EnemyIndex];
				if (Enemy.CurrentHP <= 0)
				{
					continue;
				}
				const int32 TargetIndex = PickTargetIndex(Allies, Enemy.TargetPriority, Stream);
				if (TargetIndex == INDEX_NONE)
				{
					continue;
				}
				Attacker = &Enemy;
				Defender = &Allies[TargetIndex];
			}

			if (Attacker == nullptr || Defender == nullptr)
			{
				continue;
			}

			FILCombatLogEntry Entry;
			ExecuteOneAction(*Attacker, *Defender, Stream, Entry, CriticalSuccessMax, CriticalFailureMin);
			Entry.ActingSide = ActingSide;
			Entry.ActingIndexInSide = ActingIndexInSide;
			Entry.ActingUnitId = Attacker->UnitId;
			// 兼容旧字段：我方（含队友）统一映射为 0，敌方映射为 1..N
			Entry.ActingUnitIndex = (ActingSide == EILCombatSide::Ally) ? 0 : (ActingIndexInSide + 1);
			Entry.PlayerHPAfter = GetAliveAlliesTotalHP(Allies);
			Entry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
			CollectAllyHPSnapshot(Allies, Entry.AllyHPs);
			CollectEnemyHPSnapshot(Enemies, Entry.EnemyHPs);
			OutResult.Log.Add(MoveTemp(Entry));

			// 终局判定：任意一方全灭即收束本回合（我方要全队倒下才判负）
			if (AreAllAlliesDown(Allies) || AreAllEnemiesDown(Enemies))
			{
				bEnded = true;
				break;
			}
		}

		if (!bEnded)
		{
			++Turn;
			if (Turn <= MaxTurns)
			{
				AppendTurnHeader(Turn);
			}
		}
	}

	// 终局：胜负 = 我方尚有存活且敌全灭（回合上限耗尽按失败保险处理）
	OutResult.bPlayerVictory = !AreAllAlliesDown(Allies) && AreAllEnemiesDown(Enemies);

	// 失败文案区分「队长倒下」与「队友全灭但队长还在」，避免语义错位
	const bool bLeaderDown = (Allies[0].CurrentHP <= 0);
	FILCombatLogEntry EndEntry;
	EndEntry.LogType = EILCombatLogType::CombatEnd;
	EndEntry.Message = FText::FromString(OutResult.bPlayerVictory
		? TEXT("敌人尽数倒下——你赢下了这场遭遇！")
		: (bLeaderDown ? TEXT("眼前一黑，你倒在了地上……") : TEXT("同伴们尽数倒下，你只能撤退……")));
	EndEntry.PlayerHPAfter = GetAliveAlliesTotalHP(Allies);
	EndEntry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
	CollectAllyHPSnapshot(Allies, EndEntry.AllyHPs);
	CollectEnemyHPSnapshot(Enemies, EndEntry.EnemyHPs);
	OutResult.Log.Add(MoveTemp(EndEntry));

	// 回写数据：各友方净 HP 变化，并保持旧字段（主角）兼容
	OutResult.AllyNetHpDeltas.Reserve(AllyCount);
	for (int32 Index = 0; Index < AllyCount; ++Index)
	{
		OutResult.AllyNetHpDeltas.Add(Allies[Index].CurrentHP - AllyInitialHP[Index]);
	}
	OutResult.PlayerNetHpDelta = OutResult.AllyNetHpDeltas.Num() > 0 ? OutResult.AllyNetHpDeltas[0] : 0;
}

// ---- 私有辅助 ----

int32 UILCombatSystem::RollD100(FRandomStream& Stream)
{
	// FRandRange 双端含：与检定系统同款 1-100 取值
	return static_cast<int32>(Stream.FRandRange(1, 100));
}

int32 UILCombatSystem::GetAliveEnemiesTotalHP(const TArray<FILCombatantDef>& Enemies)
{
	int32 Total = 0;
	for (const FILCombatantDef& Enemy : Enemies)
	{
		if (Enemy.CurrentHP > 0)
		{
			Total += Enemy.CurrentHP;
		}
	}
	return Total;
}

int32 UILCombatSystem::GetAliveAlliesTotalHP(const TArray<FILCombatantDef>& Allies)
{
	int32 Total = 0;
	for (const FILCombatantDef& Ally : Allies)
	{
		if (Ally.CurrentHP > 0)
		{
			Total += Ally.CurrentHP;
		}
	}
	return Total;
}

bool UILCombatSystem::AreAllEnemiesDown(const TArray<FILCombatantDef>& Enemies)
{
	for (const FILCombatantDef& Enemy : Enemies)
	{
		if (Enemy.CurrentHP > 0)
		{
			return false;
		}
	}
	return true;
}

bool UILCombatSystem::AreAllAlliesDown(const TArray<FILCombatantDef>& Allies)
{
	for (const FILCombatantDef& Ally : Allies)
	{
		if (Ally.CurrentHP > 0)
		{
			return false;
		}
	}
	return true;
}