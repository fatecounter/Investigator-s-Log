#include "Core/ILCombatSystem.h"

// ---- 构造辅助 ----

FILCombatantDef UILCombatSystem::MakeCombatantFromModel(const FILPlayerModel& Model, const FText& DisplayName)
{
	FILCombatantDef Out;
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
	// 防御数据表配漏：强制满血 + 闪避上限截断
	Out.CurrentHP = Out.MaxHP;
	Out.Evade = FMath::Min(Out.Evade, 90);
	return Out;
}

// ---- 单步结算 ----

void UILCombatSystem::ExecuteOneAction(FILCombatantDef& Attacker, FILCombatantDef& Defender,
	FRandomStream& Stream, FILCombatLogEntry& OutEntry,
	int32 CriticalSuccessMax, int32 CriticalFailureMin)
{
	OutEntry = FILCombatLogEntry();
	OutEntry.ActingUnitIndex = -1; // 实际行动方索引由整场结算器回填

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

void UILCombatSystem::RunFullCombat(FILCombatantDef Player, TArray<FILCombatantDef> Enemies,
	FRandomStream& Stream, FILCombatResult& OutResult,
	int32 CriticalSuccessMax, int32 CriticalFailureMin)
{
	OutResult = FILCombatResult();
	const int32 PlayerInitialHP = Player.CurrentHP;
	constexpr int32 MaxTurns = 50; // 回合上限保险：极端闪避对拼时强制终局

	// 行动索引表：0=玩家，1..N=敌人；稳定排序按 DEX 降序，
	// 初始顺序玩家在前 → 同值 DEX 玩家先动（COC 先攻规则）
	TArray<int32> Order;
	Order.Reserve(Enemies.Num() + 1);
	Order.Add(0);
	for (int32 i = 0; i < Enemies.Num(); ++i)
	{
		Order.Add(i + 1);
	}
	const auto GetDEX = [&Player, &Enemies](int32 UnitIndex) -> int32
	{
		return UnitIndex == 0 ? Player.DEX : Enemies[UnitIndex - 1].DEX;
	};
	Order.StableSort([&GetDEX](int32 A, int32 B)
	{
		return GetDEX(A) > GetDEX(B);
	});

	// 首条：回合头 + 初始 HP 快照（UI 血条分母由此确定）
	auto AppendTurnHeader = [&Player, &Enemies, &OutResult](int32 TurnNo)
	{
		FILCombatLogEntry Entry;
		Entry.LogType = EILCombatLogType::TurnHeader;
		Entry.Message = FText::FromString(FString::Printf(TEXT("—— 第 %d 回合 ——"), TurnNo));
		Entry.PlayerHPAfter = Player.CurrentHP;
		Entry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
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
			int32 DefenderIndex = -1;

			if (UnitIndex == 0)
			{
				// 玩家行动：攻击首个存活敌人（简化目标选择）
				if (Player.CurrentHP <= 0) { break; }
				for (int32 e = 0; e < Enemies.Num(); ++e)
				{
					if (Enemies[e].CurrentHP > 0)
					{
						Attacker = &Player;
						Defender = &Enemies[e];
						DefenderIndex = -1; // 防守方非行动索引
						break;
					}
				}
			}
			else
			{
				// 敌人行动：已倒下的跳过
				FILCombatantDef& Enemy = Enemies[UnitIndex - 1];
				if (Enemy.CurrentHP <= 0 || Player.CurrentHP <= 0) { continue; }
				Attacker = &Enemy;
				Defender = &Player;
				DefenderIndex = -1;
			}

			if (!Attacker || !Defender)
			{
				continue;
			}

			FILCombatLogEntry Entry;
			ExecuteOneAction(*Attacker, *Defender, Stream, Entry, CriticalSuccessMax, CriticalFailureMin);
			Entry.ActingUnitIndex = UnitIndex;
			Entry.PlayerHPAfter = Player.CurrentHP;
			Entry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
			OutResult.Log.Add(MoveTemp(Entry));

			// 终局判定：玩家倒下或敌全灭即收束本回合
			if (Player.CurrentHP <= 0 || AreAllEnemiesDown(Enemies))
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

	// 终局：胜负 = 玩家存活且敌全灭（回合上限耗尽按失败保险处理）
	OutResult.bPlayerVictory = (Player.CurrentHP > 0) && AreAllEnemiesDown(Enemies);

	FILCombatLogEntry EndEntry;
	EndEntry.LogType = EILCombatLogType::CombatEnd;
	EndEntry.Message = FText::FromString(OutResult.bPlayerVictory
		? TEXT("敌人尽数倒下——你赢下了这场遭遇！")
		: TEXT("眼前一黑，你倒在了地上……"));
	EndEntry.PlayerHPAfter = Player.CurrentHP;
	EndEntry.EnemyHPAfter = GetAliveEnemiesTotalHP(Enemies);
	OutResult.Log.Add(MoveTemp(EndEntry));

	OutResult.PlayerNetHpDelta = Player.CurrentHP - PlayerInitialHP;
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
