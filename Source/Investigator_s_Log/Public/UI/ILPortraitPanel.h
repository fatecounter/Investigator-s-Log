#pragma once

#include "CoreMinimal.h"
#include "UI/ILUserWidgetBase.h"
#include "ILPortraitPanel.generated.h"

class UImage;
class UTexture2D;

/**
 * 立绘装饰容器基类。
 *
 * 用途：把「立绘 + 边框 + 名字」打包成一个子控件，由战斗面板统一做显隐/位移/淡入淡出。
 * 早前 ActorPortraitPanel 与 ActorPortrait 只能平级存在，导致「容器在动、图片不动」的错位，
 * 该类把图片收进容器内部，从结构上消除这个问题。
 *
 * 使用方式：编辑器新建 Widget Blueprint，父类选 ILPortraitPanel（编辑器类列表不显示 U 前缀），
 * 内部放一个名为 PortraitImage 的 Image（BindWidgetOptional），以及任意装饰控件。
 */
UCLASS()
class UILPortraitPanel : public UILUserWidgetBase
{
	GENERATED_BODY()

public:
	/**
	 * 设置容器内立绘贴图。
	 * @param Texture 要显示的贴图；为空时仅收起内部图片，不隐藏整块容器
	 */
	void SetPortraitTexture(UTexture2D* Texture);

	/**
	 * 容器内是否存在可用的立绘图片（供外层判断能否把设图工作委派进来）。
	 * @return 内部 PortraitImage 有效时返回 true
	 */
	bool HasPortraitImage() const;

protected:
	/** 容器内的立绘图片（子 WBP 中必须存在且命名为 PortraitImage）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> PortraitImage;
};