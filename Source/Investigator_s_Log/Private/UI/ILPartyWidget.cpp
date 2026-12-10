// 队伍页面实现：每次打开都从会话子系统现取数据重建列表，页面自身不缓存成员状态。

#include "UI/ILPartyWidget.h"

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Core/ILPlayerModel.h"
#include "Engine/Texture2D.h"
#include "Styling/SlateColor.h"
#include "Subsystems/ILGameSessionSubsystem.h"
#include "UI/ILPartyEntry.h"

void UILPartyWidget::NativeConstruct()
{
	Super::NativeConstruct(); // 父类负责成对调用 SubscribeSession/UnsubscribeSession

	if (CloseButton != nullptr)
	{
		CloseButton->OnClicked.AddDynamic(this, &UILPartyWidget::HandleCloseClicked);
	}

	// 常驻视口 + 初始隐藏：与任务页/对话页同一惯例，避免上屏瞬间闪一帧空页面
	HidePartyPage();
}

void UILPartyWidget::ShowPartyPage()
{
	RefreshPartyPage();
	SetVisibility(ESlateVisibility::Visible);
}

void UILPartyWidget::HidePartyPage()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

bool UILPartyWidget::IsPartyPageVisible() const
{
	const ESlateVisibility CurrentVisibility = GetVisibility();
	return CurrentVisibility != ESlateVisibility::Collapsed && CurrentVisibility != ESlateVisibility::Hidden;
}

void UILPartyWidget::HandleCloseClicked()
{
	// 只广播：输入上下文回退由 PlayerController 统一决策，UI 不反向操作控制器
	OnCloseRequested.Broadcast();
}

void UILPartyWidget::RefreshPartyPage()
{
	if (MemberList == nullptr)
	{
		// 控件缺失只告警不崩：WBP 尚未放置容器时页面仍能打开（只是没有列表）
		UE_LOG(LogTemp, Warning, TEXT("[Party] MemberList 未绑定，跳过刷新"));
		return;
	}
	MemberList->ClearChildren();

	UILGameSessionSubsystem* Session = GetSession();
	if (Session == nullptr)
	{
		return;
	}
	const FILPlayerModel& Model = Session->GetModel();

	// 主角恒为第一条：上限取属性派生值；Max<=0 时传 -1 表示不显示该条，避免出现 0% 死条
	const int32 PlayerMaxHP = Model.Attributes.GetMaxHP();
	const int32 PlayerMaxSAN = Model.Attributes.GetMaxSAN();
	const float PlayerHPPercent = (PlayerMaxHP > 0)
		? static_cast<float>(Model.CurrentHP) / static_cast<float>(PlayerMaxHP)
		: -1.f;
	const float PlayerSANPercent = (PlayerMaxSAN > 0)
		? static_cast<float>(Model.CurrentSAN) / static_cast<float>(PlayerMaxSAN)
		: -1.f;

	const FText PlayerName = PlayerDisplayName.IsEmpty()
		? FText::FromString(TEXT("调查员"))
		: PlayerDisplayName;
	AddEntryRow(PlayerName, PlayerPortrait, PlayerHPPercent, PlayerSANPercent, FText::GetEmpty(), false);

	// 同伴：容器原始顺序即入队顺序；已离队（bIsGone）不显示
	int32 AllyCount = 0;
	for (const FILPartyMemberState& Member : Model.Party)
	{
		if (Member.bIsGone)
		{
			continue;
		}
		++AllyCount;

		// DisplayName 允许为空，退回 MemberId，避免列表出现空白名字
		const FText MemberName = Member.DisplayName.IsEmpty()
			? FText::FromName(Member.MemberId)
			: Member.DisplayName;

		UTexture2D* Portrait = nullptr;
		if (const TObjectPtr<UTexture2D>* Found = PortraitMap.Find(Member.MemberId))
		{
			Portrait = Found->Get();
		}

		const float HPPercent = (Member.MaxHP > 0)
			? static_cast<float>(Member.CurrentHP) / static_cast<float>(Member.MaxHP)
			: -1.f;
		const float SANPercent = (Member.MaxSAN > 0)
			? static_cast<float>(Member.CurrentSAN) / static_cast<float>(Member.MaxSAN)
			: -1.f;

		// 背叛优先于崩溃显示：两者同时成立时，玩家更需要知道「他不可信」
		FText Status;
		if (Member.bIsBetrayed)
		{
			Status = FText::FromString(TEXT("已背叛"));
		}
		else if (Member.bIsBroken)
		{
			Status = FText::FromString(TEXT("濒临崩溃"));
		}

		AddEntryRow(MemberName, Portrait, HPPercent, SANPercent, Status, Member.bIsBetrayed);
	}

	// 空态提示：只有主角时给一行说明，避免只有一条记录显得像数据缺失
	if (EmptyHintText != nullptr)
	{
		EmptyHintText->SetVisibility(AllyCount == 0
			? ESlateVisibility::SelfHitTestInvisible
			: ESlateVisibility::Collapsed);
	}
}

void UILPartyWidget::AddEntryRow(const FText& InName, UTexture2D* InPortrait,
	float InHPPercent, float InSANPercent, const FText& InStatus, bool bInNameRed)
{
	if (MemberList == nullptr)
	{
		return;
	}

	// 首选行控件蓝图；未配置时退化为纯文本行，保证最小 WBP 配置即可看到内容
	if (PartyEntryClass != nullptr)
	{
		if (UILPartyEntry* Entry = CreateWidget<UILPartyEntry>(this, PartyEntryClass))
		{
			Entry->SetupEntry(InName, InPortrait, InHPPercent, InSANPercent, InStatus, bInNameRed);
			MemberList->AddChildToVerticalBox(Entry);
			return;
		}
	}

	UTextBlock* FallbackText = NewObject<UTextBlock>(MemberList);
	if (FallbackText == nullptr)
	{
		return;
	}
	FallbackText->SetText(InName);
	FallbackText->SetColorAndOpacity(FSlateColor(
		bInNameRed ? FLinearColor(0.95f, 0.30f, 0.30f) : FLinearColor::White));
	MemberList->AddChildToVerticalBox(FallbackText);
}