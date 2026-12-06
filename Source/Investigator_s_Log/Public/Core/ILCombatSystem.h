#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Core/ILCombatTypes.h"
#include "Core/ILPlayerModel.h"
#include "ILCombatSystem.generated.h"

/**
 * d100 战斗的纯函数结算器（与 UILCheckSystem 同级同模式）。
 *
 * 设计约束（对应策划战斗数值表）：
 * - 先攻 = DEX 降序，同值我方先动；
 * - 命中 = d100 ≤ 攻击方 CombatSkill；
 * - 闪避 = d100 ≤ 防守方 Evade（构造时已按 DEX×3 上限 90 截断）；
 * - 伤害 = FRandRange(DamageMin, DamageMax)；大成功（01-05）额外 +1d6；
 *   大失败（96-100）攻击方自伤 1d3；
 * - 我方全灭判负、敌全灭判胜、回合上限保险判负。
 *
 * 全部为纯 C++ 静态方法（不带 UFUNCTION）：调用方仅为对话运行器与
 * Automation 测试，无蓝图直调需求；临界值由调用方注入（Core 层不读
 * DeveloperSettings，保持可独立测试，与检定系统同一架构约定）。
 */
UCLASS()
class UILCombatSystem : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 从角色模型构造我方战斗单位（主角与队友共用同一套技能/属性体系）。
	 * 闪避 = DEX×3（上限 90）；攻击技能取格斗（EILSkill::Fighting，未配置回退 5）；
	 * 武器暂固定小刀 1d4（多身份武器差异留扩展点）。
	 * 构造出的单位阵营固定为我方，目标策略为「优先残血」。
	 * @param Model       角色模型（取当前 HP、DEX、格斗值）
	 * @param DisplayName 战斗日志显示名
	 * @return 满配置的我方战斗单位
	 */
	static FILCombatantDef MakeCombatantFromModel(const FILPlayerModel& Model, const FText& DisplayName);

	/**
	 * 从数据表模板构造敌人单位：拷贝全部数值并强制满血、闪避截断到 90。
	 * 阵营强制为敌方；目标策略沿用模板配置（模板未配置时默认随机选目标）。
	 * @param Template 遭遇表中的敌人模板
	 * @return 可投入战斗的敌人单位
	 */
	static FILCombatantDef MakeEnemy(const FILCombatantDef& Template);

	/**
	 * 从队友状态构造我方战斗单位（队友与主角共用同一套战斗规则）。
	 * 闪避按 COC 规则截断到 90；阵营固定为我方；目标策略为「优先残血」。
	 * 已离队（bIsGone）或已背叛（bIsBetrayed）的队友不应传入，由调用方过滤。
	 * @param Member 队友状态（取当前 HP、MaxHP、DEX、格斗、伤害骰）
	 * @return 可投入战斗的我方单位
	 */
	static FILCombatantDef MakeAllyFromPartyMember(const FILPartyMemberState& Member);

	/**
	 * 执行一次攻击动作（单步原子操作，未来手动回合制的扩展入口）。
	 * 判定顺序：大失败（自伤 1d3，CriticalFail）→ 大成功（必中 +1d6，Damage）
	 * → 命中后闪避（DodgeRoll）→ 常规伤害（Damage）。
	 * 一次动作只产出一条日志；阵营与 HP 快照由整场结算器统一回填。
	 * @param Attacker           攻击方（大失败时自身 HP 会被扣减）
	 * @param Defender           防守方（命中未闪避时 HP 被扣减，下限 0）
	 * @param Stream             随机流引用（与检定系统共用 Session 流）
	 * @param OutEntry           输出：本动作日志条目（Message 已填，快照未填）
	 * @param CriticalSuccessMax 大成功最大点数（默认 5）
	 * @param CriticalFailureMin 大失败最小点数（默认 96）
	 */
	static void ExecuteOneAction(FILCombatantDef& Attacker, FILCombatantDef& Defender,
		FRandomStream& Stream, FILCombatLogEntry& OutEntry,
		int32 CriticalSuccessMax = 5, int32 CriticalFailureMin = 96);

	/**
	 * 整场自动结算：按先攻序循环互攻直至终局，产出完整日志流水。
	 * 索引约定：Allies[0] 固定为主角，其后为参战队友；友方行动时按自身
	 * TargetPriority 选敌方目标，敌方行动时同样按 TargetPriority 选友方目标
	 * （默认随机，避免敌人永远只打主角导致队友无存在感）。
	 * @param Allies              我方阵容（拷贝传入；索引 0 必须为主角）
	 * @param Enemies             敌方阵容（拷贝传入）
	 * @param Stream              随机流引用
	 * @param OutResult           输出：完整日志 + 胜负 + 各角色 HP 净变化
	 * @param CriticalSuccessMax  大成功最大点数（默认 5）
	 * @param CriticalFailureMin  大失败最小点数（默认 96）
	 */
	static void RunFullCombat(TArray<FILCombatantDef> Allies, TArray<FILCombatantDef> Enemies,
		FRandomStream& Stream, FILCombatResult& OutResult,
		int32 CriticalSuccessMax = 5, int32 CriticalFailureMin = 96);

private:
	/** 掷一次 d100（1-100，与检定系统同款取值方式，保证流行为一致）。 */
	static int32 RollD100(FRandomStream& Stream);

	/** 全部存活敌人 HP 之和（敌方总血条的实时分子）。 */
	static int32 GetAliveEnemiesTotalHP(const TArray<FILCombatantDef>& Enemies);

	/** 全部存活友方 HP 之和（我方总血条的实时分子，含主角与队友）。 */
	static int32 GetAliveAlliesTotalHP(const TArray<FILCombatantDef>& Allies);

	/** 是否所有敌人均已倒下。 */
	static bool AreAllEnemiesDown(const TArray<FILCombatantDef>& Enemies);

	/** 是否所有友方均已倒下（全队倒下才判负，队长单独倒下不结束战斗）。 */
	static bool AreAllAlliesDown(const TArray<FILCombatantDef>& Allies);
};