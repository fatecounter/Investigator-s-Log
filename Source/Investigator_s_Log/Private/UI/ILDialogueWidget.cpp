#include "UI/ILDialogueWidget.h"

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Data/ILGameSettings.h"
#include "Subsystems/ILDialogueRunner.h"
#include "Types/SlateEnums.h"
#include "UI/ILDialogueChoiceEntry.h"

void UILDialogueWidget::ShowNode(const FILDialogueNode& Node, UILDialogueRunner* Runner)
{
	RunnerPtr = Runner;
	CurrentNode = Node;

	SetVisibility(Node.Choices.Num() > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Visible);

	// 旁白节点（SpeakerId == "Narrator"）使用旁白样式：名字栏显示「旁白」或隐藏，
	// 正文改用可配颜色与斜体，与人物台词明确区分
	const bool bIsNarration = Node.SpeakerId.ToString().Equals(TEXT("Narrator"), ESearchCase::IgnoreCase);
	if (SpeakerNameText)
	{
		if (bIsNarration)
		{
			if (NarrationSpeakerLabel.IsEmpty())
			{
				SpeakerNameText->SetVisibility(ESlateVisibility::Collapsed);
			}
			else
			{
				SpeakerNameText->SetVisibility(ESlateVisibility::HitTestInvisible);
				SpeakerNameText->SetText(NarrationSpeakerLabel);
			}
		}
		else
		{
			SpeakerNameText->SetVisibility(ESlateVisibility::HitTestInvisible);
			SpeakerNameText->SetText(FText::FromName(Node.SpeakerId));
		}
	}
	if (DialogueText)
	{
		DialogueText->SetText(Node.Text);
		DialogueText->SetColorAndOpacity(FSlateColor(bIsNarration ? NarrationTextColor : FLinearColor::White));

		// 斜体：FSlateFontInfo 无 Italic 开关，改 TypefaceFontName 切字型（字体资产无该字型时自动回落常规）
		FSlateFontInfo Font = DialogueText->GetFont();
		Font.TypefaceFontName = (bIsNarration && bNarrationItalic) ? FName(TEXT("Italic")) : FName(TEXT("Regular"));
		DialogueText->SetFont(Font);
	}
	// 立绘键为空则隐藏占位；PortraitId → 贴图的映射由 WBP 蓝图按命名约定增强
	if (PortraitImage)
	{
		PortraitImage->SetVisibility(Node.PortraitId.IsNone() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	// 继续按钮：线性节点（含收尾句）显示供点击推进；选项节点隐藏（由选项列表接管）
	if (ContinueButton)
	{
		ContinueButton->SetVisibility(Node.Choices.Num() > 0 ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	BuildChoiceEntries();
}

void UILDialogueWidget::HideDialogue()
{
	SetVisibility(ESlateVisibility::Collapsed);
	if (ChoiceList)
	{
		ChoiceList->ClearChildren();
	}
	RunnerPtr = nullptr;
}

void UILDialogueWidget::SetRollPending(bool bPending)
{
	// 等待骰子动画期间锁选项交互；真正的防重复由运行器的 bWaitingForRoll 兜底
	if (ChoiceList)
	{
		ChoiceList->SetVisibility(bPending ? ESlateVisibility::HitTestInvisible : ESlateVisibility::SelfHitTestInvisible);
	}
	// 继续按钮同步锁定：骰子播放期间隐藏，结束后按当前节点类型恢复（线性节点才显示）
	if (ContinueButton)
	{
		ContinueButton->SetVisibility(bPending
			? ESlateVisibility::Collapsed
			: (CurrentNode.Choices.Num() > 0 ? ESlateVisibility::Collapsed : ESlateVisibility::Visible));
	}
}

void UILDialogueWidget::BuildChoiceEntries()
{
	if (ChoiceList == nullptr)
	{
		return;
	}
	// 兜底：无论上一状态如何，重建选项时恢复可点击（防止任何路径遗漏解锁）
	ChoiceList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ChoiceList->ClearChildren();

	UILDialogueRunner* Runner = RunnerPtr.Get();
	if (Runner == nullptr)
	{
		return;
	}

	const UILGameSettings* Settings = GetDefault<UILGameSettings>();
	for (int32 Index = 0; Index < CurrentNode.Choices.Num(); ++Index)
	{
		const FILDialogueChoice& Choice = CurrentNode.Choices[Index];
		UILDialogueChoiceEntry* Entry = CreateWidget<UILDialogueChoiceEntry>(this, ChoiceEntryClass);
		if (Entry == nullptr)
		{
			continue;
		}

		const bool bEnabled = Runner->IsChoiceEnabled(Choice);
		// 成功率预估：把全局大成功/大失败配置注入检定工具，保证与实际掷骰判定一致
		const float Chance = Runner->GetChoiceSuccessChance(Choice);
		Entry->Setup(Choice, Index, bEnabled, Chance);
		Entry->OnChoiceClicked.AddDynamic(this, &UILDialogueWidget::HandleChoiceClicked);
		ChoiceList->AddChildToVerticalBox(Entry);
	}
}

void UILDialogueWidget::HandleChoiceClicked(int32 ChoiceIndex)
{
	if (UILDialogueRunner* Runner = RunnerPtr.Get())
	{
		Runner->SelectChoice(ChoiceIndex);
	}
}

FReply UILDialogueWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 线性节点点击推进：Advance 对带选项节点与骰子等待期内部直接忽略
	if (UILDialogueRunner* Runner = RunnerPtr.Get())
	{
		Runner->Advance();
	}
	return FReply::Handled();
}

void UILDialogueWidget::HandleContinueClicked()
{
	// 「继续」按钮：与点击面板同语义，仅线性节点可见时可达
	if (UILDialogueRunner* Runner = RunnerPtr.Get())
	{
		Runner->Advance();
	}
}

void UILDialogueWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 构建后绑定继续按钮（父类 NativeConstruct 负责订阅生命周期，此处只做控件事件）
	if (ContinueButton)
	{
		ContinueButton->OnClicked.AddDynamic(this, &UILDialogueWidget::HandleContinueClicked);
	}
}
