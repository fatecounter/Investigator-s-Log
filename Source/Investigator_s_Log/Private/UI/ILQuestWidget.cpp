// 任务页面实现：所有内容在打开时从会话子系统现取，页面自身不缓存进度。

#include "UI/ILQuestWidget.h"

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/DataTable.h"
#include "Quest/ILQuestLibrary.h"
#include "Styling/SlateColor.h"
#include "Subsystems/ILGameSessionSubsystem.h"

void UILQuestWidget::NativeConstruct()
{
	Super::NativeConstruct(); // 父类负责成对调用 SubscribeSession/UnsubscribeSession

	if (CloseButton != nullptr)
	{
		CloseButton->OnClicked.AddDynamic(this, &UILQuestWidget::HandleCloseClicked);
	}

	// 常驻视口 + 初始隐藏：与对话/战斗面板一致，避免 AddToViewport 后闪一帧空面板
	HideQuestPage();
}

void UILQuestWidget::NativeDestruct()
{
	if (CloseButton != nullptr)
	{
		CloseButton->OnClicked.RemoveDynamic(this, &UILQuestWidget::HandleCloseClicked);
	}

	Super::NativeDestruct();
}

void UILQuestWidget::SubscribeSession()
{
	Super::SubscribeSession();

	// 订阅对话推进：页面开着时支线状态可即时归位，无需玩家手动关开
	if (UILGameSessionSubsystem* Session = GetSession())
	{
		Session->OnDialogueNodeChanged.AddDynamic(this, &UILQuestWidget::HandleDialogueNodeChanged);
	}
}

void UILQuestWidget::UnsubscribeSession()
{
	if (UILGameSessionSubsystem* Session = GetSession())
	{
		Session->OnDialogueNodeChanged.RemoveDynamic(this, &UILQuestWidget::HandleDialogueNodeChanged);
	}

	Super::UnsubscribeSession();
}

void UILQuestWidget::ShowQuestPage()
{
	RefreshQuestPage();
	SetVisibility(ESlateVisibility::Visible);
}

void UILQuestWidget::HideQuestPage()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

bool UILQuestWidget::IsQuestPageVisible() const
{
	const ESlateVisibility CurrentVisibility = GetVisibility();
	return CurrentVisibility != ESlateVisibility::Collapsed && CurrentVisibility != ESlateVisibility::Hidden;
}

void UILQuestWidget::HandleCloseClicked()
{
	HideQuestPage();
}

void UILQuestWidget::HandleDialogueNodeChanged(FName NodeId)
{
	// 形参仅作刷新信号，不参与判定（避免无用警告）
	(void)NodeId;

	// 关闭状态下刷新毫无意义：玩家看不到，还白白重建控件
	if (IsQuestPageVisible())
	{
		RefreshQuestPage();
	}
}

void UILQuestWidget::RefreshQuestPage()
{
	UILGameSessionSubsystem* Session = GetSession();
	if (Session == nullptr)
	{
		return;
	}

	if (TitleText != nullptr)
	{
		TitleText->SetText(FText::FromString(TEXT("调查员手记 · 任务")));
	}

	if (MainProgressText != nullptr)
	{
		MainProgressText->SetText(UILQuestLibrary::BuildMainProgressText(Session, DialogueTable));
	}

	if (SideQuestList != nullptr)
	{
		TArray<FILQuestViewEntry> Unlocked = UILQuestLibrary::CollectQuestEntries(
			QuestTable, Session, /*bInOnlyCurrentAct=*/true, /*bInOnlyCompleted=*/false);

		// 已完成条目统一归入下方「已完成支线」区，避免同一任务在两块重复出现
		Unlocked.RemoveAll([](const FILQuestViewEntry& Entry)
		{
			return Entry.State == EILQuestState::Completed;
		});

		RebuildList(SideQuestList, Unlocked, FText::FromString(TEXT("（本幕暂无已解锁支线）")));
	}

	if (CompletedQuestList != nullptr)
	{
		// 不过滤幕：已完成支线跨幕保留，这是本页面的核心需求之一
		const TArray<FILQuestViewEntry> Completed = UILQuestLibrary::CollectQuestEntries(
			QuestTable, Session, /*bInOnlyCurrentAct=*/false, /*bInOnlyCompleted=*/true);

		RebuildList(CompletedQuestList, Completed, FText::FromString(TEXT("（暂无已完成支线）")));
	}
}

void UILQuestWidget::RebuildList(UVerticalBox* InContainer, const TArray<FILQuestViewEntry>& InEntries, const FText& InEmptyHint)
{
	if (InContainer == nullptr)
	{
		return;
	}

	InContainer->ClearChildren();

	if (InEntries.Num() == 0)
	{
		// 空列表也要给一行提示，否则玩家会以为面板没生效
		UTextBlock* HintText = NewObject<UTextBlock>(InContainer);
		if (HintText != nullptr)
		{
			HintText->SetText(InEmptyHint);
			HintText->SetColorAndOpacity(FSlateColor(FLinearColor(0.65f, 0.65f, 0.65f)));
			InContainer->AddChildToVerticalBox(HintText);
		}
		return;
	}

	for (const FILQuestViewEntry& Entry : InEntries)
	{
		// 优先用行控件蓝图；未指定时退化为纯文本行，保证最小 WBP 配置即可验收
		if (QuestEntryClass != nullptr)
		{
			if (UILQuestEntry* Row = CreateWidget<UILQuestEntry>(this, QuestEntryClass))
			{
				Row->SetupEntry(Entry);
				InContainer->AddChildToVerticalBox(Row);
				continue;
			}
		}

		UTextBlock* LineText = NewObject<UTextBlock>(InContainer);
		if (LineText == nullptr)
		{
			continue;
		}

		LineText->SetText(FText::FromString(FString::Printf(TEXT("%s %s　%s"),
			*UILQuestEntry::GetStateText(Entry.State).ToString(),
			*Entry.DisplayName.ToString(),
			*Entry.Description.ToString())));

		// 动态创建的文本块沿用 Slate 默认字体（FSlateFontInfo 默认即引擎默认字体）：不额外设置字体，
		// 避免依赖 WBP 侧的具体字体资产；需要统一视觉时，用户配好行控件蓝图即会走上面的分支
		const FLinearColor StateColor = (Entry.State == EILQuestState::Completed)
			? FLinearColor(0.35f, 0.85f, 0.45f)
			: FLinearColor(0.55f, 0.80f, 1.0f);
		LineText->SetColorAndOpacity(FSlateColor(StateColor));

		InContainer->AddChildToVerticalBox(LineText);
	}
}