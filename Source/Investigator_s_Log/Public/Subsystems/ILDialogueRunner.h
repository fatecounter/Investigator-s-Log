#pragma once

#include "CoreMinimal.h"
#include "Data/ILDataTypes.h"
#include "ILDialogueRunner.generated.h"

class UDataTable;
class UILGameSessionSubsystem;

/**
 * 对话运行器：驱动数据表对话分支的状态机（进入节点 → 选项/检定 → 分叉 → 收敛）。
 *
 * 职责边界：只做节点推进与规则调用，不认识任何 Widget——骰子动画通过
 * Session 的 OnDiceRollRequested 委托交给 UI，动画结束由 UI 回调 ResolveRoll 继续，
 * 保证表现层可整体替换；副作用（线索/SAN/HP/标记/技能点）全部经会话子系统入口。
 */
UCLASS()
class UILDialogueRunner : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * 绑定数据源与会话服务（GameMode 每关装配时调用一次）。
	 * @param InDialogueTable 对话表（行结构 FILDialogueNode）
	 * @param InClueTable 线索表（行结构 FILClueRow，供扩展校验）
	 * @param InSession 会话子系统
	 */
	void Initialize(UDataTable* InDialogueTable, UDataTable* InClueTable, UILGameSessionSubsystem* InSession);

	/** 从指定节点开始对话。 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void StartAt(FName NodeId);

	/** 线性节点推进到 NextNodeId（带选项的节点必须显式选择，推进被忽略）。 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void Advance();

	/**
	 * 选择第 ChoiceIndex 个选项（下标对应 GetAvailableChoices 结果）。
	 * 校验顺序：等待骰子中 → 选项可用性 → 步数充足；需要检定时掷骰并等待动画。
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void SelectChoice(int32 ChoiceIndex);

	/** 骰子动画播完后由 UI 调用：应用检定结果并跳转成功/失败分支。 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void ResolveRoll();

	/** 是否正在等待骰子动画（期间禁止再次选择）。 */
	UFUNCTION(BlueprintPure, Category = "Dialogue")
	bool IsWaitingForRoll() const { return bWaitingForRoll; }

	/**
	 * 取当前节点数据。
	 * @param OutNode 输出节点副本
	 * @return 节点存在返回 true
	 */
	UFUNCTION(BlueprintPure, Category = "Dialogue")
	bool GetCurrentNode(FILDialogueNode& OutNode) const;

	/** 当前节点的选项列表副本（未过滤，配合 IsChoiceEnabled 做置灰）。 */
	UFUNCTION(BlueprintPure, Category = "Dialogue")
	TArray<FILDialogueChoice> GetAvailableChoices() const;

	/**
	 * 选项当前是否可选（前置线索/标记/一次性检查）。
	 * @param Choice 目标选项
	 * @return 可选返回 true；不满足则 UI 置灰
	 */
	UFUNCTION(BlueprintPure, Category = "Dialogue")
	bool IsChoiceEnabled(const FILDialogueChoice& Choice) const;

	/**
	 * 选项检定成功率（悬停 tooltip 显示用），与 RollCheck 判定边界一致。
	 * @param Choice 目标选项
	 * @return 0.0-1.0
	 */
	UFUNCTION(BlueprintPure, Category = "Dialogue")
	float GetChoiceSuccessChance(const FILDialogueChoice& Choice) const;

	/**
	 * 从存档恢复运行器状态（GameMode 装配 Runner 后、对话开始前调用）。
	 * @param InUsedChoiceIds 已使用的一次性选项集合
	 * @param InSeed 检定随机流种子
	 */
	void RestoreState(const TSet<FName>& InUsedChoiceIds, int32 InSeed);

	/** 检定随机流当前种子（存档时取走用于复现）。 */
	int32 GetRollSeed() const { return RollStream.GetCurrentSeed(); }

	/** 已使用的一次性选项集合只读视图（存档时取走）。 */
	const TSet<FName>& GetUsedChoiceIds() const { return UsedChoiceIds; }

	/** 待决战斗日志只读视图（战斗面板回放数据源）。 */
	const TArray<FILCombatLogEntry>& GetPendingCombatLog() const { return PendingCombatResult.Log; }

	/** 本场战斗的我方阵容快照（演出层解析参战 Actor 用）。 */
	const TArray<FILCombatantDef>& GetPendingCombatAllies() const { return PendingCombatAllies; }

	/** 本场战斗的敌方阵容快照。 */
	const TArray<FILCombatantDef>& GetPendingCombatEnemies() const { return PendingCombatEnemies; }

	/** 本场战斗的随机流快照（值拷贝，供会话初始化）。 */
	FRandomStream GetPendingCombatStream() const { return PendingCombatStream; }

	/** 本场战斗的大成功阈值。 */
	int32 GetPendingCombatCriticalSuccessMax() const { return PendingCombatCriticalSuccessMax; }

	/** 本场战斗的大失败阈值。 */
	int32 GetPendingCombatCriticalFailureMin() const { return PendingCombatCriticalFailureMin; }

	/**
	 * 用外部结算结果收尾战斗：回写 HP（主角归零走昏迷链）→ 广播 → 进入胜负节点。
	 * 与原 ResolveCombat 的唯一区别是结果来源，HP 回写顺序逐条复用。
	 * @param InResult 本场战斗的最终结果
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void ResolveCombatWith(const FILCombatResult& InResult);

	/** 是否有战斗待回放（回放期间禁止再次选择，防止面板重入）。 */
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsCombatPending() const { return bCombatPending; }

	/** 战斗面板播完后调用：回写 HP（归零走昏迷链）→ 广播 → 进入胜利/失败节点。 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void ResolveCombat();

private:
	/**
	 * 进入节点：应用副作用（必得线索/SAN/HP/标记/技能点/检查点）后广播节点变更；
	 * 节点缺失或 None 视为对话结束，仅广播不报错。
	 */
	void EnterNode(FName NodeId);

	/** 按检定结果跳转成功/失败节点（大成功/大失败特殊剧情待表数据就绪后接入）。 */
	void ApplyRollOutcome(EILRollResult Result);

	/** 对话表（行结构 FILDialogueNode）。 */
	UPROPERTY()
	TObjectPtr<UDataTable> DialogueTable;

	/** 线索表（行结构 FILClueRow）。 */
	UPROPERTY()
	TObjectPtr<UDataTable> ClueTable;

	/** 会话子系统（副作用与广播的唯一通道）。 */
	UPROPERTY()
	TObjectPtr<UILGameSessionSubsystem> Session;

	/** 当前节点 ID；None 表示对话未开始或已结束。 */
	FName CurrentNodeId;

	/** 是否等待骰子动画播完。 */
	bool bWaitingForRoll = false;

	/** 待结算检定快照（UI 动画展示用）。 */
	FILDiceRoll PendingRoll;

	/** 待跳转的成功节点。 */
	FName PendingSuccessNodeId;

	/** 待跳转的失败节点。 */
	FName PendingFailureNodeId;

	/** 本次检定是否在失败时扣步（选中时缓存，检定出结果后消费）。 */
	bool bPendingConsumeStep = false;

	/** 待扣步的动作类型（搜查/问询等，仅用于消耗归类）。 */
	EILActionType PendingStepCostType = EILActionType::Ask;

	/** 已使用的一次性选项（bOnceOnly 置灰依据，须随存档持久化）。 */
	TSet<FName> UsedChoiceIds;

	/** 是否有战斗已结算待回放（ResolveCombat 前禁止再次选择/推进）。 */
	bool bCombatPending = false;

	/** 待回放的整场战斗结果（战斗面板逐条播放其 Log）。 */
	FILCombatResult PendingCombatResult;

	/** 战斗胜利后进入的节点。 */
	FName PendingVictoryNodeId;

	/** 战斗失败（HP 归零）后进入的节点（昏迷演出）。 */
	FName PendingDefeatNodeId;

	/** 本场战斗参战队友的 MemberId 顺序（与 AllyNetHpDeltas[1..] 一一对位回写）。 */
	TArray<FName> PendingAllyMemberIds;

	/** 本场战斗的我方阵容快照（广播 OnCombatStarted 前填好，供会话初始化）。 */
	UPROPERTY()
	TArray<FILCombatantDef> PendingCombatAllies;

	/** 本场战斗的敌方阵容快照。 */
	UPROPERTY()
	TArray<FILCombatantDef> PendingCombatEnemies;

	/** 本场战斗使用的随机流快照（与对话检定流分开，避免互相扰动）。 */
	FRandomStream PendingCombatStream;

	/** 本场战斗的大成功阈值（Runner 侧暂存，供会话初始化复用同一份配置）。 */
	int32 PendingCombatCriticalSuccessMax = 5;

	/** 本场战斗的大失败阈值。 */
	int32 PendingCombatCriticalFailureMin = 96;

	/** 对话检定独立随机流（与会话掷骰隔离，便于单独复现）。 */
	FRandomStream RollStream;
};
