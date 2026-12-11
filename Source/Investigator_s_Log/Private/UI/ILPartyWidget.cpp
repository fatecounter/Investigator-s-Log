// 队伍页面实现：固定槽位方案 —— 不创建、不销毁任何控件，只刷新已有槽位的内容与显隐。

#include "UI/ILPartyWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Core/ILPlayerModel.h"
#include "Engine/Texture2D.h"
#include "Subsystems/ILGameSessionSubsystem.h"
#include "UI/ILPartyEntry.h"

namespace
{
	/**
	 * 按成员 ID 查找队伍成员（线性查找，避免依赖 FindPartyMember 的 const 形态）。
	 * @param InModel    玩家模型
	 * @param InMemberId 成员 ID
	 * @return 找到返回成员指针；未入队返回 nullptr
	 */
	const FILPartyMemberState* FindMember(const FILPlayerModel& InModel, FName InMemberId)
	{
		for (const FILPartyMemberState& Candidate : InModel.Party)
		{
			if (Candidate.MemberId == InMemberId)
			{
				return &Candidate;
			}
		}
		return nullptr;
	}

	/**
	 * 按成员 ID 填充并显隐一个固定槽位。
	 * @param InEntry       槽位控件；为空表示 WBP 没放该卡片，静默跳过
	 * @param InMemberId    成员 ID（Margaret / Elias / Ruth），必须与 MemberId 完全一致
	 * @param InModel       玩家模型
	 * @param InPortraitMap 头像映射（key 为 MemberId）；可空
	 */
	void RefreshMemberSlot(UILPartyEntry* InEntry, FName InMemberId, const FILPlayerModel& InModel,
		const TMap<FName, TObjectPtr<UTexture2D>>& InPortraitMap)
	{
		if (InEntry == nullptr)
		{
			return;
		}

		const FILPartyMemberState* Member = FindMember(InModel, InMemberId);
		// 未入队或已离队：整卡收起，保证「加入队伍后才显示」
		if (Member == nullptr || Member->bIsGone)
		{
			InEntry->SetVisibility(ESlateVisibility::Collapsed);
			return;
		}

		// DisplayName 允许为空，退回 MemberId，避免出现空白名字
		const FText MemberName = Member->DisplayName.IsEmpty()
			? FText::FromName(Member->MemberId)
			: Member->DisplayName;

		UTexture2D* Portrait = nullptr;
		if (const TObjectPtr<UTexture2D>* Found = InPortraitMap.Find(InMemberId))
		{
			Portrait = Found->Get();
		}

		// Max 为 0 时传 -1，让卡片隐藏对应进度条而不是显示 0% 死条
		const float HPPercent = (Member->MaxHP > 0)
			? static_cast<float>(Member->CurrentHP) / static_cast<float>(Member->MaxHP)
			: -1.f;
		const float SANPercent = (Member->MaxSAN > 0)
			? static_cast<float>(Member->CurrentSAN) / static_cast<float>(Member->MaxSAN)
			: -1.f;

		// 背叛优先于崩溃显示：两者同时成立时，玩家更需要知道「他不可信」
		FText Status;
		if (Member->bIsBetrayed)
		{
			Status = FText::FromString(TEXT("已背叛"));
		}
		else if (Member->bIsBroken)
		{
			Status = FText::FromString(TEXT("濒临崩溃"));
		}

		InEntry->SetupEntry(MemberName, Portrait, HPPercent, SANPercent, Status, Member->bIsBetrayed);
		InEntry->SetVisibility(ESlateVisibility::Visible);
	}
}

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
	UILGameSessionSubsystem* Session = GetSession();
	if (Session == nullptr)
	{
		return;
	}
	const FILPlayerModel& Model = Session->GetModel();

	// 主角槽位恒显示：上限取属性派生值，Max<=0 时传 -1 表示不显示该条
	if (PlayerEntry != nullptr)
	{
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
		PlayerEntry->SetupEntry(PlayerName, PlayerPortrait, PlayerHPPercent, PlayerSANPercent, FText::GetEmpty(), false);
		PlayerEntry->SetVisibility(ESlateVisibility::Visible);
	}

	// 三个固定队友槽位：未入队即 Collapsed，入队后填数据并显示
	RefreshMemberSlot(PartyEntry_Margaret.Get(), FName(TEXT("Margaret")), Model, PortraitMap);
	RefreshMemberSlot(PartyEntry_Elias.Get(), FName(TEXT("Elias")), Model, PortraitMap);
	RefreshMemberSlot(PartyEntry_Ruth.Get(), FName(TEXT("Ruth")), Model, PortraitMap);

	// 空态提示：队伍里还没有 NPC 时给一行说明
	if (EmptyHintText != nullptr)
	{
		EmptyHintText->SetVisibility(Model.Party.Num() == 0
			? ESlateVisibility::SelfHitTestInvisible
			: ESlateVisibility::Collapsed);
	}
}
