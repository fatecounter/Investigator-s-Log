#pragma once

#include "CoreMinimal.h"
#include "Core/ILTypes.h"
#include "GameFramework/PlayerController.h"
#include "ILPlayerController.generated.h"

class AILTopDownPawn;
class UInputAction;
class UInputMappingContext;
class UILCombatWidget;
class UILDialogueRunner;
class UILDialogueWidget;
class UILDiceRollWidget;
class UILHUDWidget;
class UILInteractionComponent;
class UILNarrationWidget;
class UILResultWidget;

/**
 * 玩家控制器：负责输入上下文切换（探索/对话/菜单）、UI 输入模式与交互触发。
 * 不承载任何游戏规则判定（规则在 Core 层与会话子系统）。
 */
UCLASS()
class AILPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AILPlayerController();

	/**
	 * 切换输入映射上下文，三态互斥。
	 * @param ContextName "Exploration" / "Dialogue" / "Menu"
	 */
	UFUNCTION(BlueprintCallable, Category = "Input")
	void SwitchInputContext(FName ContextName);

	/**
	 * 切换 UI 输入模式。
	 * @param bUIOnly true 为仅 UI（弹窗时暂停移动）；false 为 Game+UI 并行
	 */
	UFUNCTION(BlueprintCallable, Category = "Input")
	void SetUIInputMode(bool bUIOnly);

	/** HUD 界面类（蓝图内指定 WBP_HUD）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UILHUDWidget> HUDWidgetClass;

	/** 对话界面类（WBP_Dialogue）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UILDialogueWidget> DialogueWidgetClass;

	/** 骰子面板类（WBP_DiceRoll）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UILDiceRollWidget> DiceRollWidgetClass;

	/** 结算界面类（WBP_Result）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UILResultWidget> ResultWidgetClass;

	/** 战斗面板类（WBP_Combat）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UILCombatWidget> CombatWidgetClass;

	/** 场景旁白字幕类（WBP_Narration，父类 UILNarrationWidget）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UILNarrationWidget> NarrationWidgetClass;

protected:
	/** BeginPlay 后创建常驻 UI 并订阅会话委托（对话推进/骰子请求/结算）。 */
	void InitSessionUI();

	/** 对话节点推进（NodeId 为 None 表示对话结束，收起界面并切回探索态）。 */
	UFUNCTION()
	void HandleDialogueNodeChanged(FName NodeId);

	/** 骰子检定请求：弹出检定面板，倒计时结束后由面板回调 ResolveRoll。 */
	UFUNCTION()
	void HandleDiceRollRequested(const FILDiceRoll& Roll);

	/** 周目结束：显示结算界面（唯一点破隐藏机制处）。 */
	UFUNCTION()
	void HandleRunFinished(FName EndingId);

	/** 骰子动画结束：解锁对话选项列表（与 SetRollPending(true) 成对）。 */
	UFUNCTION()
	void HandleDiceRollResolved();

	/** 战斗开始：动态取运行器并弹出战斗面板回放（与 HandleCombatFinished 成对）。 */
	UFUNCTION()
	void HandleCombatStarted(FName EncounterId);

	/** 战斗回放结束：收起面板并交还输入（后续 OnDialogueNodeChanged 接管对话 UI）。 */
	UFUNCTION()
	void HandleCombatFinished();

	// ---- 世界动作执行器（Runner 副作用请求 → 本类落地黑屏/传送/销毁/切关）----

	/** 转场请求：收起对话 → 黑屏淡入 → 延时传送 Pawn → 淡出变亮。 */
	UFUNCTION()
	void HandleTeleportRequested(FName TargetTag);

	/** 转场定时回调：执行实际传送（BindUObject 携带参数需 UFUNCTION）。 */
	UFUNCTION()
	void ExecuteTeleport(FName TargetTag);

	/** 剧情消失请求：按 Tag 销毁场景 Actor（记账已在 Session 完成）。 */
	UFUNCTION()
	void HandleDespawnRequested(FName ActorTag);

	/** 关卡切换请求：黑屏淡入 → 延时 OpenLevel。 */
	UFUNCTION()
	void HandleLevelSwitchRequested(FName LevelName);

	/** 切关定时回调：执行 OpenLevel。 */
	UFUNCTION()
	void ExecuteLevelSwitch(FName LevelName);

	/** 转场/切关时收起对话 UI 并切回探索态（与对话自然结束同一表现）。 */
	void EndDialoguePresentation();

	// ---- 场景旁白字幕（GameMode 查表 → Session 广播 → 本类延迟播放）----

	/** 场景旁白请求：暂存文本并延迟到黑屏淡入结束后播放（覆盖式，先清上一场景残留）。 */
	UFUNCTION()
	void HandleSceneNarrationsRequested(const TArray<FText>& Lines);

	/** 延迟回调：把暂存的旁白交给字幕控件连播。 */
	void StartPendingNarrations();

	/** 立即清空旁白字幕队列（切场景/读档时调用）。 */
	UFUNCTION(BlueprintCallable, Category = "UI|Narration")
	void ClearNarrations();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

	/** 交互键触发（转发给交互检测组件）。 */
	void OnInteractPressed();

	/** 对话推进键触发（空格；转发运行器 Advance，带选项节点内部自动忽略）。 */
	void OnSkipOrAdvancePressed();

	/** 跳跃键触发（空格；转发当前 Pawn 的 Jump，仅探索态 Pawn 有效）。 */
	void OnJumpPressed();

	/** 调试：F5 保存周目（存档槽 ILSaveSlot），屏幕消息反馈结果。 */
	UFUNCTION()
	void DebugSaveRun();

	/** 调试：F9 读取周目并刷新 HUD，屏幕消息反馈结果。 */
	UFUNCTION()
	void DebugLoadRun();

	/** 探索态输入映射上下文。 */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> ExplorationContext;

	/** 对话态输入映射上下文。 */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DialogueContext;

	/** 菜单态输入映射上下文。 */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> MenuContext;

	/** 交互输入动作（E 键）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

	/** 对话推进输入动作（空格；IA_SkipOrAdvance）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> SkipOrAdvanceAction;

	/** 跳跃输入动作（空格；探索态）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;

	/** 交互检测组件（控制器持有，与 Pawn 解耦）。 */
	UPROPERTY(VisibleAnywhere, Category = "Interaction")
	TObjectPtr<UILInteractionComponent> InteractionComponent;

	/** 常驻 HUD 实例。 */
	UPROPERTY()
	TObjectPtr<UILHUDWidget> HUDWidget;

	/** 对话界面实例。 */
	UPROPERTY()
	TObjectPtr<UILDialogueWidget> DialogueWidget;

	/** 骰子面板实例。 */
	UPROPERTY()
	TObjectPtr<UILDiceRollWidget> DiceRollWidget;

	/** 结算界面实例（首次结算时懒创建）。 */
	UPROPERTY()
	TObjectPtr<UILResultWidget> ResultWidget;

	/** 战斗面板实例（InitSessionUI 创建，事件驱动显示）。 */
	UPROPERTY()
	TObjectPtr<UILCombatWidget> CombatWidget;

	/** 旁白字幕实例（InitSessionUI 创建，常驻，事件驱动播放）。 */
	UPROPERTY()
	TObjectPtr<UILNarrationWidget> NarrationWidget;

	/** 当前挂起的旁白延迟播放定时器（重新请求时重置）。 */
	FTimerHandle NarrationStartTimer;

	/** 旁白播放前的延迟秒数（与开场黑屏淡入 0.6s 对齐）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI|Narration")
	float NarrationStartDelay = 0.7f;

	/** 暂存的待播放旁白文本（延迟窗口内可被新请求覆盖）。 */
	TArray<FText> PendingNarrations;

	/** 转场延迟执行定时器（成员句柄便于防重入清旧）。 */
	FTimerHandle TeleportTimerHandle;

	/** 会话委托是否已订阅（防重复绑定）。 */
	bool bSessionDelegatesBound = false;
};
