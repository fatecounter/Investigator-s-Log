// 任务列表单行控件实现：只做显示刷新，不查询任何子系统。

#include "UI/ILQuestEntry.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Styling/SlateColor.h"

FText UILQuestEntry::GetStateText(EILQuestState InState)
{
	switch (InState)
	{
	case EILQuestState::Completed:
		return FText::FromString(TEXT("【已完成】"));
	case EILQuestState::Active:
		return FText::FromString(TEXT("【未完成】"));
	default:
		return FText::FromString(TEXT("【未解锁】"));
	}
}

void UILQuestEntry::SetupEntry(const FILQuestViewEntry& InEntry)
{
	// 状态配色：已完成用暗绿、进行中用浅蓝，玩家一眼可区分（不依赖任何图片资源）
	const bool bCompleted = (InEntry.State == EILQuestState::Completed);
	const FLinearColor StateColor = bCompleted
		? FLinearColor(0.35f, 0.85f, 0.45f)
		: FLinearColor(0.55f, 0.80f, 1.0f);

	if (QuestNameText != nullptr)
	{
		QuestNameText->SetText(InEntry.DisplayName);
	}

	if (QuestDescText != nullptr)
	{
		QuestDescText->SetText(InEntry.Description);
		// 描述为空时整块收起，避免出现空行占位把列表撑开
		QuestDescText->SetVisibility(InEntry.Description.IsEmpty()
			? ESlateVisibility::Collapsed
			: ESlateVisibility::SelfHitTestInvisible);
	}

	if (QuestStateText != nullptr)
	{
		QuestStateText->SetText(GetStateText(InEntry.State));
		QuestStateText->SetColorAndOpacity(FSlateColor(StateColor));
	}

	if (QuestStateBar != nullptr)
	{
		QuestStateBar->SetColorAndOpacity(StateColor);
	}
}