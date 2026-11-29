#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ILNarrationWidget.generated.h"

class UBorder;
class UTextBlock;

/** 旁白播放阶段（淡入/停留/淡出/条间隔的内部状态机）。 */
UENUM()
enum class EILNarrationPhase : uint8
{
	/** 空闲（控件已折叠）。 */
	Idle,
	/** 淡入中。 */
	FadeIn,
	/** 停留中。 */
	Hold,
	/** 淡出中。 */
	FadeOut,
	/** 条与条之间的小间隔。 */
	Gap,
};

/**
 * 场景旁白字幕控件（C++ 驱动淡入淡出，不依赖 WBP 动画资产）。
 *
 * 设计约束：
 * - 只做表现，不查表、不改玩家模型；输入由玩家控制器转发（点击 / 推进键）。
 * - 根控件设为 SelfHitTestInvisible（自身不命中、子级可命中），仅字幕条本身可被点击，不遮挡全屏操作。
 * - 全程不切换输入上下文、不调 SetUIInputMode，因此旁白期间玩家可自由移动与交互。
 */
UCLASS()
class UILNarrationWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * 播放一组旁白（覆盖当前队列与状态，用于场景切换时清场）。
	 * @param Lines 按播放顺序排列的旁白文本；空数组（或全为空文本）等价于 StopAndClear
	 */
	UFUNCTION(BlueprintCallable, Category = "Narration")
	void PlayLines(const TArray<FText>& Lines);

	/** 停止播放并清空队列，立即折叠。 */
	UFUNCTION(BlueprintCallable, Category = "Narration")
	void StopAndClear();

	/**
	 * 跳过当前条（仅当正在播放且该条允许跳过时）。
	 * @return 消耗了本次输入返回 true；当前条不可跳过或未在播放返回 false，调用方应把输入继续往下传
	 */
	UFUNCTION(BlueprintCallable, Category = "Narration")
	bool SkipCurrent();

	/** 是否正在播放（含淡入/停留/淡出/条间隔）。 */
	UFUNCTION(BlueprintPure, Category = "Narration")
	bool IsPlaying() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 字幕文本（WBP 中命名为 NarrationText，缺失时静默不崩）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NarrationText;

	/** 字幕底板（可选；存在时优先整体控制其透明度，缺失时退化到文本透明度）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> NarrationPanel;

	/** 淡入时长（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Narration|Timing")
	float FadeInSeconds = 0.6f;

	/** 淡出时长（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Narration|Timing")
	float FadeOutSeconds = 0.6f;

	/** 自适应停留：每字秒数（Hold = 字数 * PerChar + Base，并 Clamp 到 [Min, Max]）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Narration|Timing")
	float HoldSecondsPerChar = 0.12f;

	/** 自适应停留的基础秒数。 */
	UPROPERTY(EditDefaultsOnly, Category = "Narration|Timing")
	float HoldBaseSeconds = 1.5f;

	/** 停留时长下限（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Narration|Timing")
	float MinHoldSeconds = 2.5f;

	/** 停留时长上限（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Narration|Timing")
	float MaxHoldSeconds = 8.f;

	/** 条与条之间的间隔（秒），避免两条字幕视觉粘连。 */
	UPROPERTY(EditDefaultsOnly, Category = "Narration|Timing")
	float LineGapSeconds = 0.15f;

private:
	/** 开始播放队列中第 Index 条。 */
	void ShowLine(int32 Index);

	/** 结束当前条，推进到队列下一条或折叠收尾。 */
	void AdvanceLine();

	/** 设置整体不透明度（优先作用底板，退化到文本）。 */
	void ApplyOpacity(float Opacity);

	/** 待播放文本队列。 */
	TArray<FText> Queue;

	/** 当前行在 Queue 中的索引。 */
	int32 CurrentIndex = INDEX_NONE;

	/** 当前状态机阶段。 */
	EILNarrationPhase Phase = EILNarrationPhase::Idle;

	/** 当前阶段已累计秒数。 */
	float PhaseElapsed = 0.f;

	/** 当前条停留总时长（ShowLine 时算好）。 */
	float CurrentHoldSeconds = 0.f;

	/** 当前条是否允许跳过。 */
	bool bCurrentSkippable = true;
};