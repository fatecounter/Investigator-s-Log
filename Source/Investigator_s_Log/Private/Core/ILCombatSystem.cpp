#include "Core/ILCombatSystem.h"
#include "Core/ILCombatSession.h"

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

// ---- 整场结算（兼容包装） ----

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

	// 兼容包装：内部改走会话状态机（同一套判定、同一套随机流消耗次序），
	// 签名与产出结构保持不变，调用方与 Automation 测试无需改动
	UILCombatSession* Session = NewObject<UILCombatSession>();
	Session->Initialize(Allies, Enemies, Stream, CriticalSuccessMax, CriticalFailureMin);
	Session->BeginCombat();
	Session->RunToCompletion();
	Session->FinalizeResult(OutResult);

	// 回写随机流：保持「与调用方共用同一个流」的语义，后续检定继续沿用
	Stream = Session->GetStreamMutable();
}

// ---- 私有辅助 ----

int32 UILCombatSystem::RollD100(FRandomStream& Stream)
{
	// FRandRange 双端含：与检定系统同款 1-100 取值
	return static_cast<int32>(Stream.FRandRange(1, 100));
}
