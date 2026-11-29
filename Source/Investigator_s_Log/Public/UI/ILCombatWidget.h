#pragma once

#include "CoreMinimal.h"
#include "Core/ILCombatTypes.h"
#include "UI/ILUserWidgetBase.h"
#include "ILCombatWidget.generated.h"

class UILDialogueRunner;
class UTextBlock;
class UProgressBar;

/**
 * 战斗回放面板：逐条播放自动结算出的战斗日志（约 EntryPlayInterval 秒/条），
 * 同步刷新我方/敌方血条；播完把推进权交还运行器 ResolveCombat()
 * （回写 HP → 广播 → 进入胜利/失败节点），与骰子面板 PlayRoll→ResolveRoll 完全对称。
 * 敌方血条展示为「存活敌人 HP 之和 / 初始之和」，多敌人场景表现稳定。
 */
UCLASS(Abstract)
class UILCombatWidget : public UILUserWidgetBase
{
	GENERATED_BODY()

public:
	/**
	 * 弹出战斗面板并开始逐条回放。
	 * @param InRunner 对话运行器（弱引用；日志拉取与播完回调 ResolveCombat）
	 */
	void PlayCombat(UILDialogueRunner* InRunner);

	/** 收起面板并取消未触发的计时（与 PlayCombat 成对收尾）。 */
	void HidePanel();

protected:
	virtual void NativeDestruct() override;

	/** 单条推进：按日志类型刷标题/血条，并追加滚动文本；播完调 Runner->ResolveCombat。 */
	void AdvanceEntry();

	/** 战斗标题（如遭遇名或「第 N 回合」）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CombatTitleText;

	/** 我方血条（分子/分母来自日志快照）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> PlayerHPBar;

	/** 敌方血条（存活敌 HP 之和 / 初始之和）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> EnemyHPBar;

	/** 战斗日志滚动文本（WBP 中勾自动换行）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CombatLogText;

	/** 单条日志播放间隔（秒），为 WBP 动画预留节奏。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.1"))
	float EntryPlayInterval = 0.7f;

private:
	/** 逐条推进循环计时器。 */
	FTimerHandle EntryTimerHandle;

	/** 回放日志缓存（进入面板时从运行器整体拷贝）。 */
	TArray<FILCombatLogEntry> CachedLog;

	/** 当前播放到的条目下标。 */
	int32 CurrentEntryIndex = 0;

	/** 我方血条分母（取首条快照=战斗开始时 HP）。 */
	int32 PlayerMaxHP = 1;

	/** 敌方血条分母（取首条快照=敌方初始 HP 之和）。 */
	int32 EnemyInitialHP = 1;

	/** 累计日志文本（换行拼接，直接整段 SetText）。 */
	FString AccumulatedText;

	/** 对话运行器弱引用。 */
	TWeakObjectPtr<UILDialogueRunner> RunnerPtr;
};
