#pragma once

#include "CoreMinimal.h"
#include "ILCombatTypes.generated.h"

/**
 * 战斗日志条目类型。
 * 一次攻击动作压缩为一条日志（判定结果决定类型），UI 按条逐个回放；
 * 回合头与终局为全局条目，不对应具体单位。
 */
UENUM(BlueprintType)
enum class EILCombatLogType : uint8
{
	/** 回合开始头（全局条目，快照刷新血条）。 */
	TurnHeader	UMETA(DisplayName = "回合头"),
	/** 攻击判定——未命中。 */
	AttackRoll	UMETA(DisplayName = "攻击未命中"),
	/** 攻击命中但被闪避。 */
	DodgeRoll	UMETA(DisplayName = "闪避成功"),
	/** 伤害结算（含大成功加伤）。 */
	Damage		UMETA(DisplayName = "造成伤害"),
	/** 大失败：攻击方自伤。 */
	CriticalFail UMETA(DisplayName = "大失败自伤"),
	/** 战斗终局（全局条目）。 */
	CombatEnd	UMETA(DisplayName = "战斗结束")
};

/**
 * 战斗单位定义（玩家与敌人共用）。
 * 玩家侧由 UILCombatSystem::MakeCombatantFromModel 从玩家模型构造；
 * 敌人侧来自遭遇数据表模板，MakeEnemy 负责满血化与闪避上限截断。
 */
USTRUCT(BlueprintType)
struct FILCombatantDef
{
	GENERATED_BODY()

	/** 单位标识（玩家固定 "Player"，敌人按 "Thug_1" 类风格命名，仅日志与调试用）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	FName UnitId;

	/** 显示名（战斗日志文案用）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	FText DisplayName;

	/** 最大生命值。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	int32 MaxHP = 10;

	/** 当前生命值；归零即失去战斗能力（玩家侧等价战败昏迷）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	int32 CurrentHP = 10;

	/** 敏捷：决定先攻顺序（高者先动，同值玩家先）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	int32 DEX = 10;

	/** 闪避值（COC 规则 = DEX×3，上限 90；由构造函数方截断，本字段不自动计算）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	int32 Evade = 30;

	/** 攻击技能值（玩家取格斗技能，敌人取格斗数值）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	int32 CombatSkill = 30;

	/** 武器伤害骰下限（含）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	int32 DamageMin = 1;

	/** 武器伤害骰上限（含）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	int32 DamageMax = 3;
};

/**
 * 战斗日志单条快照。
 * 每条附带双方 HP 快照，UI 回放时无需自行追踪伤害流水；
 * HP 快照由整场结算器（RunFullCombat）统一写入，单步接口不负责。
 */
USTRUCT(BlueprintType)
struct FILCombatLogEntry
{
	GENERATED_BODY()

	/** 条目类型。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	EILCombatLogType LogType = EILCombatLogType::TurnHeader;

	/** 演出文本（如「教团打手掷出 37——命中！」）。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	FText Message;

	/** 该时点玩家 HP 快照。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	int32 PlayerHPAfter = 0;

	/** 该时点全部存活敌人 HP 之和（敌方总血条分母由首条快照提供）。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	int32 EnemyHPAfter = 0;

	/** 行动方索引：0=玩家，1..N=对应敌人；回合头/终局等全局条目为 -1。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	int32 ActingUnitIndex = -1;
};

/**
 * 整场自动结算结果。
 * Log 首条固定为携带初始 HP 快照的回合头，末条固定为 CombatEnd；
 * PlayerNetHpDelta 供上层一次性回写玩家 HP（归零由既有昏迷链处理）。
 */
USTRUCT(BlueprintType)
struct FILCombatResult
{
	GENERATED_BODY()

	/** 完整战斗日志（按发生顺序）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TArray<FILCombatLogEntry> Log;

	/** 玩家是否获胜（敌全灭为胜；玩家 HP 归零或触发回合上限为负）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	bool bPlayerVictory = false;

	/** 玩家 HP 净变化（非正数；结算完成后一次性回写模型）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	int32 PlayerNetHpDelta = 0;
};
