#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Core/ILCombatTypes.h"
#include "ILCombatSession.generated.h"

/** 战斗推进阶段。 */
UENUM(BlueprintType)
enum class EILCombatPhase : uint8
{
	/** 尚未开战（Initialize 之后、BeginCombat 之前）。 */
	NotStarted			UMETA(DisplayName = "未开始"),
	/** 等待玩家为当前我方单位下达指令。 */
	AwaitingPlayerCommand	UMETA(DisplayName = "等待玩家指令"),
	/** 等待自动行动（队友与敌人共用同一分支）。 */
	AwaitingEnemyAction		UMETA(DisplayName = "等待自动行动"),
	/** 终局已定。 */
	Finished			UMETA(DisplayName = "已结束")
};

/**
 * 一场战斗的会话状态机（手动回合制与全自动回放共用的唯一推进入口）。
 *
 * 设计要点：
 * - 判定在本类内部同步完成（每步调用 UILCombatSystem::ExecuteOneAction），
 *   演出层只消费日志条目，绝不允许把判定搬到动画回调里；
 * - 非主角的我方单位（队友）与敌人走同一条自动行动分支，各自按自身
 *   TargetPriority 选目标，避免「敌人永远只打主角」；
 * - 随机流的消耗次序必须与旧的 RunFullCombat 一致，否则固定种子测试会漂移。
 *
 * 生命周期：由 GameMode / PlayerController 侧 NewObject 创建，随战斗结束释放；
 * 不持有任何 Actor 引用，纯数据对象。
 */
UCLASS(BlueprintType)
class UILCombatSession : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * 填装双方阵容与随机流（不消耗随机数）。
	 * @param InAllies             我方阵容，索引 0 必须为主角
	 * @param InEnemies            敌方阵容
	 * @param InStream             随机流（与检定系统共用同一 Session 流）
	 * @param InCriticalSuccessMax 大成功最大点数
	 * @param InCriticalFailureMin 大失败最小点数
	 */
	void Initialize(const TArray<FILCombatantDef>& InAllies, const TArray<FILCombatantDef>& InEnemies,
		const FRandomStream& InStream, int32 InCriticalSuccessMax = 5, int32 InCriticalFailureMin = 96);

	/**
	 * 建立先攻序并追加第 1 回合头，随后定位到第一个可行动单位。
	 * 空阵容时直接进入 Finished（不产生任何日志，与旧实现一致）。
	 * @return 正常开战时返回 true
	 */
	bool BeginCombat();

	/** 战斗是否已终局。 */
	bool IsFinished() const { return Phase == EILCombatPhase::Finished; }

	/** 当前推进阶段。 */
	EILCombatPhase GetPhase() const { return Phase; }

	/** 当前行动者阵营。 */
	EILCombatSide GetActingSide() const { return ActingSide; }

	/** 当前行动者在本阵营内的索引。 */
	int32 GetActingIndexInSide() const { return ActingIndexInSide; }

	/** 当前回合号（从 1 开始）。 */
	int32 GetCurrentTurnNumber() const { return Turn; }

	/** 我方阵容（只读，HUD 显示与演出解析 Actor 用）。 */
	const TArray<FILCombatantDef>& GetAllies() const { return Allies; }

	/** 敌方阵容（只读）。 */
	const TArray<FILCombatantDef>& GetEnemies() const { return Enemies; }

	/**
	 * 取指定阵营指定索引的单位定义。
	 * @return 索引非法时返回 nullptr
	 */
	const FILCombatantDef* GetCombatant(EILCombatSide InSide, int32 InIndexInSide) const;

	/** 存活敌人的索引列表（HUD 生成目标列表用）。 */
	TArray<int32> GetAliveEnemyIndices() const;

	/**
	 * 玩家为当前我方单位下达指令。
	 * 只在 AwaitingPlayerCommand 阶段有效；攻击必须给出存活目标。
	 * @param InCommand           指令类型
	 * @param InTargetIndexInSide 目标在敌方阵营内的索引（防御与逃跑忽略）
	 * @return 指令被接受并已执行时返回 true
	 */
	bool SubmitPlayerCommand(EILCombatCommand InCommand, int32 InTargetIndexInSide);

	/**
	 * 主角使用战斗特技。
	 * 技能走独立判定（不享受大成功加伤与大失败自伤），并要求冷却已结束。
	 * @param InSkill             技能类型（None 视为无效）
	 * @param InTargetIndexInSide 目标在敌方阵营内的索引（格挡姿态忽略）
	 * @return 技能被接受并已执行时返回 true
	 */
	bool SubmitPlayerSkill(EILCombatSkill InSkill, int32 InTargetIndexInSide);

	/** 技能冷却是否已结束（None 恒为 true）。 */
	bool IsSkillReady(EILCombatSkill InSkill) const;

	/** 距离可用还需几回合（0 表示可用）。 */
	int32 GetSkillCooldownRemaining(EILCombatSkill InSkill) const;

	/**
	 * 自动行动（敌方与队友共用）：按自身 TargetPriority 选目标并执行一次动作。
	 * 只在 AwaitingEnemyAction 阶段有效。
	 * @return 被执行时返回 true
	 */
	bool ExecuteAutoAction();

	/**
	 * 取出并清空「自上次调用以来」产生的日志条目，供演出层逐条播放。
	 * 未取走的条目会累积，不会丢失。
	 */
	void ConsumePendingEntries(TArray<FILCombatLogEntry>& OutEntries);

	/** 自动下指令跑完整场（复刻旧 RunFullCombat 的全部行为与随机流消耗）。 */
	void RunToCompletion();

	/**
	 * 产出结果快照（完整日志 + 胜负 + 各友方 HP 净变化）。
	 * 空阵容退化时保持旧行为：不填 AllyNetHpDeltas。
	 */
	void FinalizeResult(FILCombatResult& OutResult) const;

	/** 内部随机流（兼容包装结束后回写外部引用）。 */
	FRandomStream& GetStreamMutable() { return Stream; }

	/** 内部随机流只读访问。 */
	const FRandomStream& GetStream() const { return Stream; }

	/**
	 * 从候选阵容中按策略挑一个存活目标。
	 * 公开以便测试与 HUD 复用同一套选择规则；Random 策略会消耗一次随机数。
	 * @return 命中索引；无存活目标返回 INDEX_NONE
	 */
	static int32 PickTargetIndex(const TArray<FILCombatantDef>& InCandidates,
		EILTargetPriority InPriority, FRandomStream& InStream);

private:
	/** 执行一次动作（行动者取当前行动者，目标由调用方确定）并回填日志。 */
	void PerformAction(int32 InTargetIndexInSide);

	/**
	 * 执行一次技能动作（独立判定，不复用 ExecuteOneAction）。
	 * @param InSkill             技能类型
	 * @param InTargetIndexInSide 目标索引（格挡姿态忽略）
	 */
	void PerformSkillAction(EILCombatSkill InSkill, int32 InTargetIndexInSide);

	/** 技能冷却回合数（0 表示无冷却）。 */
	static int32 GetSkillCooldownTurns(EILCombatSkill InSkill);

	/** 按先攻序推进到下一个存活单位；绕回时开新回合，超出回合上限则终局。 */
	void AdvanceToNextActor();

	/** 追加一条回合头日志（同时进入完整日志与待播队列）。 */
	void AppendTurnHeader();

	/** 收束战斗：算胜负、追加终局条目、切到 Finished。 */
	void FinishCombat();

	/** 任意一方全灭即应终局。 */
	bool EvaluateTermination() const;

	/** 按全局索引取单位（我方 0..A-1，敌方 A..A+N-1）。 */
	FILCombatantDef* GetCombatantByGlobalIndex(int32 InGlobalIndex);

	/** 追加一条日志到完整日志与待播队列。 */
	void AddEntry(const FILCombatLogEntry& InEntry);

	/** 全部存活敌人 HP 之和。 */
	static int32 GetAliveEnemiesTotalHP(const TArray<FILCombatantDef>& InEnemies);

	/** 全部存活友方 HP 之和。 */
	static int32 GetAliveAlliesTotalHP(const TArray<FILCombatantDef>& InAllies);

	/** 是否所有敌人均已倒下。 */
	static bool AreAllEnemiesDown(const TArray<FILCombatantDef>& InEnemies);

	/** 是否所有友方均已倒下。 */
	static bool AreAllAlliesDown(const TArray<FILCombatantDef>& InAllies);

	/** 采集友方 HP 快照（含已倒下者的 0）。 */
	static void CollectAllyHPSnapshot(const TArray<FILCombatantDef>& InAllies, TArray<int32>& OutHPs);

	/** 采集敌方 HP 快照（含已倒下者的 0）。 */
	static void CollectEnemyHPSnapshot(const TArray<FILCombatantDef>& InEnemies, TArray<int32>& OutHPs);

	/** 掷一次 d100（1-100）。 */
	static int32 RollD100(FRandomStream& InStream);

	/** 我方阵容（索引 0 为主角）。 */
	TArray<FILCombatantDef> Allies;

	/** 敌方阵容。 */
	TArray<FILCombatantDef> Enemies;

	/** 开战前的各友方 HP，用于结算净变化。 */
	TArray<int32> AllyInitialHP;

	/** 先攻序（全局索引：我方 0..A-1、敌方 A..A+N-1）。 */
	TArray<int32> TurnOrder;

	/** 完整战斗日志（FinalizeResult 用）。 */
	TArray<FILCombatLogEntry> Log;

	/** 尚未被演出层取走的日志。 */
	TArray<FILCombatLogEntry> PendingEntries;

	/** 已声明防御的我方索引（持续到自己下次行动前）。 */
	TSet<int32> DefendingAllyIndices;

	/** 格挡姿态带来的额外闪避（我方索引 → 加成值），到自己下次行动时清除。 */
	TMap<int32, int32> AllyGuardBonus;

	/** 各技能可再次使用的回合号（Value = 使用时的回合号 + 冷却回合数）。 */
	TMap<EILCombatSkill, int32> PlayerSkillReadyTurn;

	/** 随机流。 */
	FRandomStream Stream;

	/** 当前阶段。 */
	EILCombatPhase Phase = EILCombatPhase::NotStarted;

	/** 当前行动者阵营。 */
	EILCombatSide ActingSide = EILCombatSide::Ally;

	/** 当前行动者在本阵营内的索引。 */
	int32 ActingIndexInSide = INDEX_NONE;

	/** 当前行动者的全局索引。 */
	int32 ActingGlobalIndex = INDEX_NONE;

	/** 先攻序游标（-1 表示尚未开始）。 */
	int32 OrderCursor = INDEX_NONE;

	/** 当前回合号。 */
	int32 Turn = 0;

	/** 大成功阈值。 */
	int32 CriticalSuccessMax = 5;

	/** 大失败阈值。 */
	int32 CriticalFailureMin = 96;

	/** 我方是否已通过逃跑脱离战斗。 */
	bool bEscaped = false;

	/** 终局胜负（FinishCombat 时确定）。 */
	bool bVictory = false;

	/** 空阵容退化标记：为真时 FinalizeResult 不填 AllyNetHpDeltas。 */
	bool bDegenerate = false;

	/** 回合上限保险：极端闪避对拼时强制终局。 */
	static constexpr int32 MaxTurns = 50;
};
