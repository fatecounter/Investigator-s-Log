#include "UI/ILPortraitPanel.h"

#include "Components/Image.h"
#include "Engine/Texture2D.h"

void UILPortraitPanel::SetPortraitTexture(UTexture2D* Texture)
{
	if (PortraitImage == nullptr)
	{
		return;
	}

	// 无图时只收起图片，不隐藏整块容器：边框与名字仍可按设计保留
	if (Texture == nullptr)
	{
		PortraitImage->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// bMatchSize = true：让图片组件按贴图尺寸自适应，避免不同尺寸立绘被拉伸
	PortraitImage->SetBrushFromTexture(Texture, /*bMatchSize=*/true);
	PortraitImage->SetVisibility(ESlateVisibility::HitTestInvisible);
}

bool UILPortraitPanel::HasPortraitImage() const
{
	return PortraitImage != nullptr;
}