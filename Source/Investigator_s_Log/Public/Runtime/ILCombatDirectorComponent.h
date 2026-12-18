#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/ILCombatTypes.h"
#include "Runtime/ILCombatCameraActor.h"
#include "UI/ILCombatCommandWidget.h"
#include "ILCombatDirectorComponent.generated.h"

class AILCombatProxyActor;
class UAnimMontage;
class UILDialogueRunner;
class UILCombatSession;

/**
 * 一个参战单位与场景 Actor 的绑定关系。
 * OriginalTransform 用于战斗结束后逐个还原，站位目标在入场时一次算好。
 */
USTRUCT()
struct FILCombatActorBinding
{
	GENERATED_BODY()

	/** 场景中的 Actor（关卡 NPC / Pawn / 临时替身）。 */
	UPROPERTY()
	TObjectPtr<AActor> Actor = nullptr;

	/** 若为临时替身，这里同时持强引用便于销毁。 */
	UPROPERTY()
	TObjectPtr<AILCombatProxyActor> Proxy = nullptr;

	/** 战斗单位标识。 */
	UPROPERTY()
	FName UnitId;

	/** 阵营。 */
	UPROPERTY()
	EILCombatSide Side = EILCombatSide::Ally;

	/** 本阵营内索引。 */
	UPROPERTY()
	int32 IndexInSide = 0;

	/** 入场前的原始变换（战斗结束还原用）。 */
	UPROPERTY()
	FTransform OriginalTransform;

	/** 对峙站位坐标。 */
	UPROPERTY()
	FVector StagingLocation = FVector::ZeroVector;

	/** 对峙站位朝向。 */
	UPROPERTY()
	FRotator StagingRotation = FRotator::ZeroRotator;

	/** 是否由本组件临时生成（结束时要销毁）。 */
	UPROPERTY()
	bool bSpawnedByCombat = false;

	/** 替身是否由锚点定位（为真时 StageAllUnits 只转身、不再移动）。 */
	UPROPERTY()
	bool bAnchored = false;
};

/**
 * 战斗演出导演。
 *
 * 唯一职责：把 UILCombatSession 产出的日志「演」出来，并驱动会话推进。
 * 判定与数值全部由会话在指令下达瞬间算完，本组件只读取结果，绝不重新判定。
 *
 * 容错优先：缺少相机类、缺少 HUD 类、缺少蒙太奇、关卡里找不到对应 Actor，
 * 都会退化为可运行的表现（位移 + 缩放脉冲 + 震屏 + 纯文字状态），不会中断战斗。
 */
UCLASS(ClassGroup = (IL), meta = (BlueprintSpawnableComponent))
class INVESTIGATOR_S_LOG_API UILCombatDirectorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 构造：本组件不需要逐帧 Tick，演出全部由定时器串行推进。 */
	UILCombatDirectorComponent();

	/**
	 * 开始一场战斗：解析参战 Actor、入场站位、接管镜头、创建 HUD，随后进入推进循环。
	 * @param InRunner  对话运行器（战斗结束时回写 HP 与进入胜负节点）
	 * @param InSession 已填装阵容的战斗会话（本方法内部会调用 BeginCombat）
	 */
	void BeginCombat(UILDialogueRunner* InRunner, UILCombatSession* InSession);

	/**
	 * 转发玩家指令（HUD 按钮或外部输入绑定都会走这里）。
	 * @param InCommand           指令类型
	 * @param InTargetIndexInSide 目标在敌方阵营内的索引（防御/逃跑忽略）
	 */
	void RequestPlayerCommand(EILCombatCommand InCommand, int32 InTargetIndexInSide);

	/**
	 * 转发玩家发动的战斗特技。
	 * @param InSkill             技能类型
	 * @param InTargetIndexInSide 目标在敌方阵营内的索引（格挡姿态忽略）
	 */
	void RequestPlayerSkill(EILCombatSkill InSkill, int32 InTargetIndexInSide);

	/** 当前是否处于战斗演出中。 */
	bool IsCombatActive() const { return bCombatActive; }

	/**
	 * 动画命中帧回调。
	 * 由 UILAnimNotify_CombatHit 通过反射 ProcessEvent 调用，必须是 UFUNCTION；
	 * 命中只影响表演时机，不参与任何数值判定。
	 */
	UFUNCTION()
	void HandleCombatHitNotify();

	// ---- 站位配置 ----

	/** 我方阵线相对战斗中心的纵向偏移（沿朝向敌方方向，负值表示在中心后方）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Staging")
	float AllyLineOffset = -200.f;

	/** 敌方阵线相对战斗中心的纵向偏移。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Staging")
	float EnemyLineOffset = 200.f;

	/** 同阵营相邻单位的横向间距。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Staging")
	float SlotSpacing = 120.f;

	/** 战斗中心相对主角位置的额外前推距离（让镜头有纵深）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Staging")
	float CenterForwardOffset = 150.f;

	/**
	 * 参战单位（主角除外）朝向的额外偏航（度）。
	 * 角色模型的正面未必是 Actor 的 +X 方向，转完身容易背对玩家；
	 * 本值作用于：关卡真实 NPC、临时替身（站位转身与出手转向）。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Staging")
	float FacingYawOffset = 180.f;

	/**
	 * 相机取景的偏航偏移（度）。只影响机位朝向，不影响站位——
	 * 调它不会搬动任何角色，因此可以放心用于修正「镜头看反了」。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float CameraYawOffset = 0.f;

	// ---- 演出节奏配置 ----

	/** 攻击方前冲距离。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Timing")
	float LungeDistance = 90.f;

	/** 主角攻击时受击方的击退距离（主角自身不做位移，避免相机跟着甩动）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Timing")
	float KnockbackDistance = 70.f;

	/** 前冲后归位的时长。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Timing")
	float LungeReturnDelay = 0.3f;

	/** 无蒙太奇时单条动作的兜底时长。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Timing")
	float ActionFallbackDuration = 1.2f;

	/** 敌方（与队友）回合的思考延迟，给玩家反应时间。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Timing")
	float EnemyThinkDelay = 0.6f;

	/** 回合头条目的停留时长。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Timing")
	float TurnHeaderHoldDuration = 0.45f;

	/** 结果文本在屏幕上停留的时长，之后交回对话流程。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Timing")
	float ResultHoldDuration = 1.6f;

	/** 命中震屏幅度（传给 Pawn 相机的震屏强度）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Timing")
	float HitShakeStrength = 0.9f;

	// ---- 资源引用（全部可空，为空即降级） ----

	/** 各角色攻击蒙太奇（Key = UnitId）；缺失时走位移兜底。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Animation")
	TMap<FName, TObjectPtr<UAnimMontage>> AttackMontages;

	/** 各角色受击蒙太奇（Key = UnitId）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Animation")
	TMap<FName, TObjectPtr<UAnimMontage>> HitMontages;

	/** 战斗相机类；为空则完全不接管镜头。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	TSubclassOf<AILCombatCameraActor> CombatCameraClass;

	/** 精简战斗 HUD 类；为空则战斗只能用外部输入通道操作。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|UI")
	TSubclassOf<UILCombatCommandWidget> CommandWidgetClass;

protected:
	/** 组件销毁时清理定时器与临时产物，避免切关后残留。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 为双方每个单位解析场景 Actor 并记录原始变换。 */
	void BuildBindings();

	/**
	 * 解析单个参战单位对应的场景 Actor。
	 * 优先级：关卡中带同 UnitId 标签的 Actor → 名字包含 UnitId 的 Actor → 主角取 Pawn → 临时替身。
	 * @param InDef         单位定义
	 * @param bOutSpawned   输出：是否为临时生成
	 * @param bOutAnchored  输出：替身是否落在关卡锚点上（此时 StageAllUnits 只转身不移动）
	 * @return 可用的场景 Actor（可能为空，调用方需容错）
	 */
	AActor* ResolveUnitActor(const FILCombatantDef& InDef, bool& bOutSpawned, bool& bOutAnchored);

	/**
	 * 查找用于替身落位的锚点 Actor（TargetPoint / 空 Actor）。
	 * 只接受「打了同 UnitId 标签、但不是角色实体」的 Actor，
	 * 这样真实 NPC 仍由 ResolveUnitActor 优先匹配，锚点只服务替身。
	 * @param InUnitId 战斗单位标识
	 * @return 找到返回锚点，否则 nullptr
	 */
	AActor* FindStagingAnchor(const FName& InUnitId) const;

	/** 计算左右对峙站位并直接摆位（入场瞬间完成，由相机混合掩盖跳跃）。 */
	void StageAllUnits();

	/** 生成并摆放战斗相机；未配置相机类时跳过。 */
	void SpawnOrReuseCamera();

	/** 创建精简 HUD 并绑定指令委托。 */
	void CreateHud();

	/** 主循环：先播完待播队列，再按阶段推进会话。 */
	void Pump();

	/** 把三个技能的冷却状态推送给 HUD（按钮可用性与剩余回合文案）。 */
	void RefreshSkillStates();

	/** 播放队列中的下一条日志。 */
	void PlayNextEntry();

	/** 播放单条日志（演出 + 排下一次 Pump）。 */
	void PlayEntry(const FILCombatLogEntry& InEntry);

	/** 把日志里的 HP 快照同步到 HUD 文本。 */
	void ApplySnapshot(const FILCombatLogEntry& InEntry);

	/** 攻击方前冲 + 受击方反馈（无蒙太奇时的主表现路径）。 */
	void PlayLungeAndImpact(const FILCombatLogEntry& InEntry);

	/**
	 * 给任意受击 Actor 做一次短促缩放脉冲（无动画资产时的兜底反馈）。
	 * @param InActor    受击方
	 * @param InStrength 强度 0~1
	 */
	void PlayHitReactOnActor(AActor* InActor, float InStrength);

	/** 取绑定里的 Actor。 */
	AActor* FindBoundActor(EILCombatSide InSide, int32 InIndexInSide) const;

	/** 按阵营与阵营内索引取绑定单位的 UnitId；找不到时返回 NAME_None。 */
	FName FindBoundUnitId(EILCombatSide InSide, int32 InIndexInSide) const;

	/** 取某一侧的阵线中心（相机取景用）。 */
	FVector GetSideCenter(EILCombatSide InSide) const;

	/** 取用于相机的朝向：站位方向按 CameraYawOffset 旋转后的结果。 */
	FVector GetCameraFacingDir() const;

	/** 组装状态行文本。 */
	FText BuildStatusText() const;

	/** 组装终局结果文本。 */
	FText BuildResultText() const;

	/** 组装敌人目标显示名列表。 */
	TArray<FText> BuildEnemyLabels() const;

	/** 收场：还原站位、归还视角、显示结果、延迟交回 Runner。 */
	void EndCombat();

	/** 清空所有定时器。 */
	void ClearTimers();

	/** 当前战斗会话。 */
	UPROPERTY()
	TObjectPtr<UILCombatSession> Session;

	/** 对话运行器（弱引用，Runner 每关重建）。 */
	UPROPERTY()
	TWeakObjectPtr<UILDialogueRunner> Runner;

	/** 参战单位绑定表。 */
	UPROPERTY()
	TArray<FILCombatActorBinding> Bindings;

	/** 战斗相机实例。 */
	UPROPERTY()
	TObjectPtr<AILCombatCameraActor> CombatCamera;

	/** 精简 HUD 实例。 */
	UPROPERTY()
	TObjectPtr<UILCombatCommandWidget> CommandWidget;

	/** 待播放的日志队列（从会话取出后逐条消费）。 */
	TArray<FILCombatLogEntry> PlaybackQueue;

	/** 当前播放位置。 */
	int32 PlaybackCursor = 0;

	/** 战斗中心点。 */
	FVector CombatCenter = FVector::ZeroVector;

	/** 我方朝向敌方的水平方向。 */
	FVector FacingDir = FVector::ForwardVector;

	/** 主循环定时器。 */
	FTimerHandle StepTimerHandle;

	/** 结果停留后交回流程的定时器。 */
	FTimerHandle ResultHoldTimerHandle;

	/** 是否处于战斗中。 */
	bool bCombatActive = false;

	/** 是否正在等待玩家指令。 */
	bool bWaitingForPlayerInput = false;

	/** 本次动作是否已播放过命中反馈（命中帧幂等，避免连打重复播）。 */
	bool bHitFeedbackPlayed = false;

	/** 是否曾把视角切到战斗相机；从未接管时结束阶段无需归还。 */
	bool bCameraTakenOver = false;
};
