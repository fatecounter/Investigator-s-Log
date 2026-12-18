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
 * 战斗阵营。
 * 用于目标选择、胜负判定，以及 UI 的分区表现（日志分栏、飘字左右半区、卡片抖动方向）。
 * 引入本字段前代码靠「ActingUnitIndex == 0 即玩家」的隐式约定，加入队友后该约定失效。
 */
UENUM(BlueprintType)
enum class EILCombatSide : uint8
{
	/** 我方：主角与参战队友。 */
	Ally	UMETA(DisplayName = "我方"),
	/** 敌方。 */
	Enemy	UMETA(DisplayName = "敌方")
};

/**
 * 行动方的目标选择策略。
 * 友方队友与敌人的模板都可配置，避免出现「敌人永远只打主角」的死板表现。
 */
UENUM(BlueprintType)
enum class EILTargetPriority : uint8
{
	/** 优先残血（HP 百分比最低）。 */
	LowestHPRatio	UMETA(DisplayName = "优先残血"),
	/** 优先威胁队长（当前实现暂等价于优先残血，留作后续扩展）。 */
	NearestToPlayer	UMETA(DisplayName = "优先威胁队长"),
	/** 从存活目标中随机选择。 */
	Random			UMETA(DisplayName = "随机")
};

/**
 * 玩家在回合内可下达的指令。
 * 手动回合制下由 HUD 或键盘按键产出，交给 UILCombatSession 执行；
 * 防御为「提前声明」式加成，不做反应窗口。
 */
UENUM(BlueprintType)
enum class EILCombatCommand : uint8
{
	/** 攻击指定敌人。 */
	Attack	UMETA(DisplayName = "攻击"),
	/** 本回合闪避提升 20，持续到自己下次行动前。 */
	Defend	UMETA(DisplayName = "防御"),
	/** 整队撤离判定，成功后立即结束战斗且不进入战败流程（撤退成功不等于被打倒）。 */
	Flee	UMETA(DisplayName = "逃跑")
};

/**
 * 玩家可用的固定战斗特技。
 * 数值直接写在 UILCombatSession 里（不走数据表），便于先用固定配置验证手感。
 */
UENUM(BlueprintType)
enum class EILCombatSkill : uint8
{
	/** 无技能（普通攻击走这条路径）。 */
	None			UMETA(DisplayName = "无"),
	/** 猛击：命中判定更难，但伤害更高。 */
	HeavyStrike		UMETA(DisplayName = "猛击"),
	/** 精准一击：必中且无视闪避。 */
	PreciseStrike	UMETA(DisplayName = "精准一击"),
	/** 格挡姿态：不造成伤害，自身闪避大幅提升。 */
	GuardStance		UMETA(DisplayName = "格挡姿态")
};

/**
 * 战斗单位定义（玩家、队友与敌人共用）。
 * 玩家与队友由 UILCombatSystem::MakeCombatantFromModel 从角色模型构造；
 * 敌人侧来自遭遇数据表模板，MakeEnemy 负责满血化与闪避上限截断。
 */
USTRUCT(BlueprintType)
struct FILCombatantDef
{
	GENERATED_BODY()

	/** 阵营：决定目标选择与胜负判定（我方 0=主角，其余为队友）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	EILCombatSide Side = EILCombatSide::Enemy;

	/** 目标选择策略：存活期间由 AI 行动时使用（敌人默认随机，队友由构造方设为优先残血）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	EILTargetPriority TargetPriority = EILTargetPriority::Random;

	/** 单位标识（主角固定 "Player"，队友/敌人按 "Margaret" 类风格命名，仅日志与调试用）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	FName UnitId;

	/** 显示名（战斗日志文案用）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	FText DisplayName;

	/** 最大生命值。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	int32 MaxHP = 10;

	/** 当前生命值；归零即失去战斗能力（主角侧等价战败昏迷）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Combatant")
	int32 CurrentHP = 10;

	/** 敏捷：决定先攻顺序（高者先动，同值我方先）。 */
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
 * 每条附带双方阵营的 HP 快照，UI 回放时无需自行追踪伤害流水；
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

	/** 该时点我方存活 HP 之和（含主角与队友；我方总血条分母由首条快照提供）。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	int32 PlayerHPAfter = 0;

	/** 该时点全部存活敌人 HP 之和（敌方总血条分母由首条快照提供）。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	int32 EnemyHPAfter = 0;

	/** 该时点各敌人 HP 快照（按敌人索引顺序，含已倒下者为 0；为空表示旧数据或未填充）。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	TArray<int32> EnemyHPs;

	/** 该时点各友方 HP 快照（按 Allies 入参顺序，0=主角；为空表示未填充）。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	TArray<int32> AllyHPs;

	/** 行动方阵营；UI 判断阵营一律用本字段，不要再用 ActingUnitIndex==0。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	EILCombatSide ActingSide = EILCombatSide::Enemy;

	/** 行动方在本阵营内的索引（我方 0=主角，1..=队友；敌方 0..=第 N 个敌人）。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	int32 ActingIndexInSide = 0;

	/** 行动方单位标识（Player / Margaret / Elias / Ruth / 敌人 UnitId）；回合头与终局为 None。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	FName ActingUnitId;

	/** 兼容字段：0=主角，1..N=敌人，-1=全局；新逻辑请改用 ActingSide + ActingIndexInSide。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	int32 ActingUnitIndex = -1;

	/** 本动作的目标在本阵营内的索引（-1 表示无目标：回合头、终局、自伤）。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	int32 TargetIndexInSide = -1;

	/** 本条目造成的伤害数值（0 表示未造成伤害），演出层用来决定飘字与抖动幅度。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	int32 DamageAmount = 0;

	/** 是否为暴击（大成功）；true 时演出层加长命中定格并放大飘字。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	bool bCritical = false;

	/** 本条动作使用的技能（None 表示普通攻击、回合头与终局）。 */
	UPROPERTY(BlueprintReadOnly, Category = "CombatLog")
	EILCombatSkill SkillTag = EILCombatSkill::None;
};

/**
 * 整场自动结算结果。
 * Log 首条固定为携带初始 HP 快照的回合头，末条固定为 CombatEnd；
 * AllyNetHpDeltas 供上层一次性回写各角色 HP（主角归零由既有昏迷链处理）。
 */
USTRUCT(BlueprintType)
struct FILCombatResult
{
	GENERATED_BODY()

	/** 完整战斗日志（按发生顺序）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TArray<FILCombatLogEntry> Log;

	/** 我方是否获胜（敌全灭为胜；我方全灭或触发回合上限为负）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	bool bPlayerVictory = false;

	/** 各友方 HP 净变化（索引与 Allies 入参一一对应，0=主角；非正数）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TArray<int32> AllyNetHpDeltas;

	/** 兼容字段：主角 HP 净变化，等价于 AllyNetHpDeltas[0]（不存在时为 0）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	int32 PlayerNetHpDelta = 0;

	/**
	 * 我方是否通过「逃跑」结束战斗。
	 * 为真时 bPlayerVictory 仍为 false，但上层不应走进战败节点（撤退成功不是被打倒）。
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	bool bPlayerEscaped = false;
};