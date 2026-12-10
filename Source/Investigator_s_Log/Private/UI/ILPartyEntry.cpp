// 队伍页面单行条目实现：只做显示刷新，不查询任何子系统。

#include "UI/ILPartyEntry.h"

#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Styling/SlateColor.h"

void UILPartyEntry::SetupEntry(const FText& InDisplayName,
	UTexture2D* InPortrait,
	float InHPPercent,
	float InSANPercent,
	const FText& InStatusText,
	bool bInNameRed)
{
	if (NameText != nullptr)
	{
		NameText->SetText(InDisplayName);
		// 背叛状态用红色名字提示，不依赖额外美术资源；其余情况显式恢复白色，
		// 避免同一控件被复用时残留上一行的颜色
		NameText->SetColorAndOpacity(FSlateColor(
			bInNameRed ? FLinearColor(0.95f, 0.30f, 0.30f) : FLinearColor::White));
	}

	if (PortraitImage != nullptr)
	{
		if (InPortrait != nullptr)
		{
			// bMatchSize=false：尺寸交由 WBP 的 Image 设置控制，防止不同比例头像把行撑变形
			PortraitImage->SetBrushFromTexture(InPortrait, /*bMatchSize=*/false);
			PortraitImage->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else
		{
			// 缺图折叠而非留白：资源未提供时不会出现白色空框
			PortraitImage->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (HPBar != nullptr)
	{
		const bool bShowHP = (InHPPercent >= 0.f);
		HPBar->SetVisibility(bShowHP ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		if (bShowHP)
		{
			HPBar->SetPercent(FMath::Clamp(InHPPercent, 0.f, 1.f));
		}
	}

	if (SANBar != nullptr)
	{
		const bool bShowSAN = (InSANPercent >= 0.f);
		SANBar->SetVisibility(bShowSAN ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		if (bShowSAN)
		{
			SANBar->SetPercent(FMath::Clamp(InSANPercent, 0.f, 1.f));
		}
	}

	if (StatusText != nullptr)
	{
		const bool bHasStatus = !InStatusText.IsEmpty();
		StatusText->SetVisibility(bHasStatus ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		if (bHasStatus)
		{
			StatusText->SetText(InStatusText);
		}
	}

	// RoleText 本轮不写入：页面未提供身份文案时保留 WBP 内的默认设计，避免无意义覆盖
}