#include "UI/ILNarrationWidget.h"

#include "Components/Border.h"
#include "Components/TextBlock.h"

void UILNarrationWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 初始折叠；透明度归零由 ApplyOpacity 统一处理（无控件时静默不崩）
	SetVisibility(ESlateVisibility::Collapsed);
	ApplyOpacity(0.f);
}

void UILNarrationWidget::PlayLines(const TArray<FText>& Lines)
{
	// 覆盖式播放：清空旧队列/旧状态，避免跨场景残留（场景切换时由控制器先 StopAndClear 再 Play）
	Queue.Reset();
	for (const FText& Line : Lines)
	{
		if (!Line.IsEmpty())
		{
			Queue.Add(Line);
		}
	}
	CurrentIndex = INDEX_NONE;
	Phase = EILNarrationPhase::Idle;
	PhaseElapsed = 0.f;

	if (Queue.Num() == 0)
	{
		StopAndClear();
		return;
	}
	ShowLine(0);
}

void UILNarrationWidget::StopAndClear()
{
	Queue.Reset();
	CurrentIndex = INDEX_NONE;
	Phase = EILNarrationPhase::Idle;
	PhaseElapsed = 0.f;
	ApplyOpacity(0.f);
	SetVisibility(ESlateVisibility::Collapsed);
}

bool UILNarrationWidget::SkipCurrent()
{
	if (!IsPlaying() || !bCurrentSkippable)
	{
		return false;
	}
	// 直接推进下一条（不播完剩余淡出），观感更利落
	AdvanceLine();
	return true;
}

bool UILNarrationWidget::IsPlaying() const
{
	return Phase != EILNarrationPhase::Idle;
}

FReply UILNarrationWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 点击字幕条即跳过当前条；未消耗则放行给上层（不阻塞场景点击/移动）
	if (SkipCurrent())
	{
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UILNarrationWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	switch (Phase)
	{
	case EILNarrationPhase::FadeIn:
	{
		PhaseElapsed += InDeltaTime;
		const float Alpha = FadeInSeconds > KINDA_SMALL_NUMBER ? PhaseElapsed / FadeInSeconds : 1.f;
		ApplyOpacity(FMath::Clamp(Alpha, 0.f, 1.f));
		if (PhaseElapsed >= FadeInSeconds)
		{
			Phase = EILNarrationPhase::Hold;
			PhaseElapsed = 0.f;
		}
		break;
	}
	case EILNarrationPhase::Hold:
	{
		PhaseElapsed += InDeltaTime;
		if (PhaseElapsed >= CurrentHoldSeconds)
		{
			Phase = EILNarrationPhase::FadeOut;
			PhaseElapsed = 0.f;
		}
		break;
	}
	case EILNarrationPhase::FadeOut:
	{
		PhaseElapsed += InDeltaTime;
		const float Alpha = FadeOutSeconds > KINDA_SMALL_NUMBER ? 1.f - PhaseElapsed / FadeOutSeconds : 0.f;
		ApplyOpacity(FMath::Clamp(Alpha, 0.f, 1.f));
		if (PhaseElapsed >= FadeOutSeconds)
		{
			Phase = EILNarrationPhase::Gap;
			PhaseElapsed = 0.f;
		}
		break;
	}
	case EILNarrationPhase::Gap:
	{
		PhaseElapsed += InDeltaTime;
		if (PhaseElapsed >= LineGapSeconds)
		{
			AdvanceLine();
		}
		break;
	}
	default:
		break;
	}
}

void UILNarrationWidget::ShowLine(int32 Index)
{
	if (!Queue.IsValidIndex(Index))
	{
		StopAndClear();
		return;
	}

	CurrentIndex = Index;
	const FText& Line = Queue[Index];

	if (NarrationText != nullptr)
	{
		NarrationText->SetText(Line);
	}

	// 停留时长按字数自适应；字数为 0 时回落到下限（空文本已在 PlayLines 过滤）
	const int32 CharCount = Line.ToString().Len();
	CurrentHoldSeconds = FMath::Clamp(
		CharCount * HoldSecondsPerChar + HoldBaseSeconds, MinHoldSeconds, MaxHoldSeconds);
	bCurrentSkippable = true;

	// 根控件用 SelfHitTestInvisible：自身不拦截，字幕条（子级）仍可被点击跳过
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ApplyOpacity(0.f);
	Phase = EILNarrationPhase::FadeIn;
	PhaseElapsed = 0.f;
}

void UILNarrationWidget::AdvanceLine()
{
	if (CurrentIndex != INDEX_NONE && Queue.IsValidIndex(CurrentIndex + 1))
	{
		ShowLine(CurrentIndex + 1);
	}
	else
	{
		StopAndClear();
	}
}

void UILNarrationWidget::ApplyOpacity(float Opacity)
{
	// 优先控制底板（连同其子级文本一起淡入淡出）；WBP 只放文本时退化到文本透明度
	if (NarrationPanel != nullptr)
	{
		NarrationPanel->SetRenderOpacity(Opacity);
	}
	else if (NarrationText != nullptr)
	{
		NarrationText->SetRenderOpacity(Opacity);
	}
}