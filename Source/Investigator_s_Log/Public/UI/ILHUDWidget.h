#pragma once

#include "CoreMinimal.h"
#include "UI/ILUserWidgetBase.h"
#include "ILHUDWidget.generated.h"

class UButton;
class UProgressBar;
class UTextBlock;
class UWidget;

/** 任务按钮点击广播（HUD 只把点击转成事件，开合逻辑由 PlayerController 决定）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FILOnQuestButtonClicked);

/** 队伍按钮点击广播（同上：HUD 只广播，不持有页面引用）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FILOnPartyButtonClicked);

/**
 * 常驻 HUD：HP 条、SAN 条、剩余步数（仅限步场景显示）。
 * 只订阅 OnStatChanged + 首次显示时按当前模型补齐一次，不主动轮询。
 */
UCLASS()
class UILHUDWidget : public UILUserWidgetBase
{
	GENERATED_BODY()

public:
	/** 任务按钮点击广播：HUD 不持有任务页面引用，避免两个界面互相依赖。 */
	UPROPERTY(BlueprintAssignable, Category = "HUD")
	FILOnQuestButtonClicked OnQuestButtonClicked;

	/** 队伍按钮点击广播：HUD 不持有队伍页面引用。 */
	UPROPERTY(BlueprintAssignable, Category = "HUD")
	FILOnPartyButtonClicked OnPartyButtonClicked;

protected:
	virtual void NativeConstruct() override;
	virtual void SubscribeSession() override;
	virtual void UnsubscribeSession() override;

	/** 任务按钮点击转发为委托广播。 */
	UFUNCTION()
	void HandleQuestButtonClicked();

	/** 队伍按钮点击转发为委托广播。 */
	UFUNCTION()
	void HandlePartyButtonClicked();

	/** 首次显示时按模型当前值补齐，避免「建好 UI 后必须等下一次变化才刷新」。 */
	void RefreshFromModel();

	/** 状态变化回调（HP/SAN/剩余步数）。 */
	UFUNCTION()
	void HandleStatChanged(int32 CurrentHP, int32 CurrentSAN, int32 RemainingSteps);

	/** HP 进度条。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> HPBar;

	/** SAN 进度条。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> SANBar;

	/** 剩余步数容器（自由探索段整体隐藏）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> StepPanel;

	/** 剩余步数文本。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StepText;

	/** 临时提示文本（如「步数已耗尽」）；可选控件。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ToastText;

	/** 任务页面入口按钮；可选控件（未在 WBP_HUD 放置时不影响编译，此时可用 J 键打开）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> QuestButton;

	/** 队伍页面入口按钮；可选控件（未在 WBP_HUD 放置时不影响编译，此时可用 K 键打开）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> PartyButton;
};