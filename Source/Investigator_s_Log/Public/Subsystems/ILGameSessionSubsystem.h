#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Core/ILPlayerModel.h"
#include "Data/ILDataTypes.h"
#include "ILGameSessionSubsystem.generated.h"

/** 会话层广播委托集合（UI 只订阅，数据流单向）。 */

/** HP/SAN/剩余步数变化（HUD 常驻刷新源）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FILOnStatChanged, int32, CurrentHP, int32, CurrentSAN, int32, RemainingSteps);

/** 获得线索（附带当前信息完整度）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FILOnClueCollected, FName, ClueId, float, CompletionRate);

/** 对话推进到新节点。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FILOnDialogueNodeChanged, FName, NodeId);

/** 周目结束（进入结算，参数为结局 ID）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FILOnRunFinished, FName, EndingId);

/** 请求播放骰子检定动画（检定面板消费）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FILOnDiceRollRequested, const FILDiceRoll&, Roll);

/** 骰子动画播完、检定后果已应用的确认信号。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FILOnDiceRollResolved);

/** 请求播放战斗回放（战斗面板消费，日志数据经 Runner 拉取）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FILOnCombatStarted, FName, EncounterId);

/** 战斗回放结束、战斗后果已应用的确认信号。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FILOnCombatFinished);

/** 请求玩家转场到带指定 Actor Tag 的目标点（PC 订阅执行黑屏淡入淡出+传送）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FILOnTeleportRequested, FName, TargetTag);

/** 请求销毁带指定 Actor Tag 的场景 Actor（PC 订阅执行；记账在 Session 内完成）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FILOnDespawnRequested, FName, ActorTag);

/** 请求切换关卡（PC 订阅执行黑屏+OpenLevel）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FILOnLevelSwitchRequested, FName, LevelName);

/** 请求播放场景旁白字幕（参数为按顺序排列的旁白文本；空数组表示清场）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FILOnSceneNarrationsRequested, const TArray<FText>&, Lines);

class UILGameSettings;

/**
 * 会话服务中枢：所有玩家状态修改的唯一入口，修改后统一广播委托。
 *
 * 关键约束：UI 与表现层只订阅委托 + 只读查询，不得直接改写玩家模型，
 * 保证数据流单向（UI 可整体替换为 Debug 文本版）；
 * 昏迷隐藏机制（HP 归零自动记账）在此统一触发，游玩过程不产生任何提示。
 */
UCLASS()
class UILGameSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// ---- 生命周期 ----

	/** 缓存全局设置并初始化随机流。 */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// ---- 只读查询 ----

	/**
	 * 取玩家模型（只读）。UI 只允许经此查询，不得缓存引用长期使用。
	 * @return 玩家模型只读引用；GameInstance 类型异常时返回静态空模型防崩
	 */
	const FILPlayerModel& GetModel() const;

	/**
	 * 取玩家当前技能值（未按难度折算）。
	 * @param Skill 目标技能
	 * @return 技能值 1-100
	 */
	UFUNCTION(BlueprintPure, Category = "Session")
	int32 GetPlayerSkillValue(EILSkill Skill) const;

	/**
	 * 取掷骰随机流（供对话运行器执行 d100；种子随存档保存以保证可复现）。
	 * @return 随机流引用
	 */
	FRandomStream& GetRollStream();

	// ---- 状态修改（唯一入口）----

	/**
	 * 施加 HP 变化；归零瞬间自动触发昏迷隐藏记账（次数+1、浪费小时数累加）。
	 * @param Delta 变化量，可为负
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void ApplyHPDelta(int32 Delta);

	/**
	 * 施加队友 HP 变化（队友归零不进入昏迷流程，是否离队由剧情标记决定）。
	 * @param MemberId 队友标识
	 * @param Delta 变化量，可为负
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void ApplyPartyHPDelta(FName MemberId, int32 Delta);

	/**
	 * 让指定队友加入队伍（幂等：已在队伍中则忽略）。
	 * 新成员按策划案默认值满血满 SAN 入场；已离队/已背叛的成员不会被重新招募。
	 * @param MemberId 队友标识（Margaret / Elias / Ruth）
	 * @return 本次确实加入返回 true；已存在、已离队或未知 ID 返回 false
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	bool AddPartyMember(FName MemberId);

	/**
	 * 施加 SAN 变化（归零仅钳制，癫狂表现由剧情层决定）。
	 * @param Delta 变化量，可为负
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void ApplySANDelta(int32 Delta);

	/**
	 * 获得线索并广播（附带按当前场景线索总数计算的信息完整度）。
	 * @param ClueId 线索 ID（CL-01 等）
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void GrantClue(FName ClueId);

	/**
	 * 尝试消耗步数（自由探索段恒成功且不计数）。
	 * @param ActionType 动作类型（当前仅用于日志归类）
	 * @param Cost 消耗步数，默认 1
	 * @return 步数充足返回 true；不足返回 false，调用方应阻止交互
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	bool TryConsumeStep(EILActionType ActionType, int32 Cost = 1);

	/**
	 * 进入场景：按场景行配置步数段并刷新场景/线索计数。
	 * @param SceneRow 场景表行（FILSceneRow）
	 * @param SceneId 场景 ID（写入玩家模型当前场景）
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void BeginScene(const FILSceneRow& SceneRow, FName SceneId);

	/** 设置剧情标记位。 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void SetFlag(FName Flag);

	/** 查询剧情标记位。 */
	UFUNCTION(BlueprintPure, Category = "Session")
	bool HasFlag(FName Flag) const;

	// ---- 剧情进度追踪（任务页面 / 主线推进的数据源）----

	/**
	 * 记录一次对话节点到达。
	 * 去重并保持首次到达顺序：重复到达不会改变 VisitedNodeOrder 中的既有位置。
	 * @param InNodeId 到达的节点 ID；None 时忽略
	 */
	UFUNCTION(BlueprintCallable, Category = "Progress")
	void MarkNodeVisited(FName InNodeId);

	/**
	 * 查询某节点是否被访问过（支线解锁/完成判定依据）。
	 * @param InNodeId 节点 ID
	 * @return 访问过返回 true
	 */
	UFUNCTION(BlueprintPure, Category = "Progress")
	bool WasNodeVisited(FName InNodeId) const;

	/**
	 * 取最近到达的节点 ID（主线进度判定依据）。
	 * @return 最近到达的节点 ID；无访问记录时返回 NAME_None
	 */
	UFUNCTION(BlueprintPure, Category = "Progress")
	FName GetLastVisitedNodeId() const;

	/** 已访问的对话节点集合（用于支线解锁/完成判定）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Progress")
	TSet<FName> VisitedNodeIds;

	/** 节点到达顺序，末位即最近到达节点（用于主线进度）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Progress")
	TArray<FName> VisitedNodeOrder;

	/** 增加未分配技能点（检定成功/支线/发现真相的奖励入口）。 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void AddSkillPoints(int32 Points);

	/** 结束周目，广播结算事件（参数为结局 ID）。 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void FinishRun(FName EndingId);

	// ---- 世界动作请求（Runner/蓝图调用；PC 订阅执行）----

	/**
	 * 请求转场：广播 OnTeleportRequested，由 PC 黑屏淡入淡出后传送 Pawn。
	 * @param TargetTag 目标点 Actor Tag（None 时忽略）
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void RequestTeleportToTag(FName TargetTag);

	/**
	 * 请求剧情消失：先把 Tag 记入 GameInstance 已消失集合（存档复现依据），再广播 OnDespawnRequested 由 PC 销毁场景 Actor。
	 * @param ActorTag 要销毁的 Actor Tag（None 时忽略）
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void RequestDespawnByTag(FName ActorTag);

	/**
	 * 请求关卡切换：广播 OnLevelSwitchRequested，由 PC 黑屏后 OpenLevel。
	 * @param LevelName 目标关卡短名（None 时忽略）
	 */
	UFUNCTION(BlueprintCallable, Category = "Session")
	void RequestLevelSwitch(FName LevelName);

	/**
	 * 广播场景旁白（GameMode 查表后调用；本类不持有旁白表，保持数据源单一）。
	 * @param Lines 按播放顺序排列的旁白文本
	 */
	void BroadcastSceneNarrations(const TArray<FText>& Lines)
	{
		OnSceneNarrationsRequested.Broadcast(Lines);
	}

	/**
	 * 取当前周目信息完整度（0-1）。
	 * @return 已收集线索数 / 当前场景线索总数；线索总数为 0 时返回 0
	 */
	float GetCompletionRate() const
	{
		return GetModel().Investigation.GetCompletionRate(CurrentTotalClueCount);
	}

	// ---- 广播（表现层只订阅）----

	/** HP/SAN/剩余步数变化。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnStatChanged OnStatChanged;

	/** 获得线索。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnClueCollected OnClueCollected;

	/** 对话推进到新节点。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnDialogueNodeChanged OnDialogueNodeChanged;

	/** 周目结束。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnRunFinished OnRunFinished;

	/** 请求骰子检定动画。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnDiceRollRequested OnDiceRollRequested;

	/** 骰子动画结束确认。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnDiceRollResolved OnDiceRollResolved;

	/** 请求战斗回放（日志数据经 Runner 拉取）。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnCombatStarted OnCombatStarted;

	/** 战斗回放结束、战斗后果已应用的确认信号。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnCombatFinished OnCombatFinished;

	/** 请求转场（黑屏淡入淡出+传送）。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnTeleportRequested OnTeleportRequested;

	/** 请求剧情消失（按 Tag 销毁场景 Actor）。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnDespawnRequested OnDespawnRequested;

	/** 请求关卡切换（黑屏+OpenLevel）。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnLevelSwitchRequested OnLevelSwitchRequested;

	/** 请求播放场景旁白字幕（空数组表示清场）。 */
	UPROPERTY(BlueprintAssignable, Category = "Session")
	FILOnSceneNarrationsRequested OnSceneNarrationsRequested;

public:
	/** 统一的状态变更广播，避免每个修改入口各写一遍；读档后 GameInstance 也用它刷新 HUD。 */
	void BroadcastStats();

private:
	/** 取可写玩家模型（内部修改专用；GameInstance 类型异常时为静态空模型）。 */
	FILPlayerModel& GetModelMutable();

	/** 全局可调参数缓存（避免每次 GetDefault 查找）。 */
	UPROPERTY()
	TObjectPtr<UILGameSettings> CachedSettings;

	/** 掷骰随机流；种子随存档保存以保证同存档结果可复现。 */
	FRandomStream RollStream;

	/** 当前场景线索总数（BeginScene 时从场景行记录，用于信息完整度）。 */
	int32 CurrentTotalClueCount = 0;
};
