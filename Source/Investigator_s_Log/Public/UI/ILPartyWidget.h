// 队伍页面：列出主角与当前在队同伴（头像 + 名字 + HP/SAN 条）。
//
// [Party] 步骤 1 调研结论（后续维护时请以此为准）：
// 1) FILPartyMemberState 定义于 Public/Core/ILPartyState.h（由 Core/ILPlayerModel.h 间接包含），
//    字段含 MemberId / DisplayName / CurrentHP / MaxHP / CurrentSAN / MaxSAN / bIsBroken / bIsBetrayed / bIsGone；
//    DisplayName 允许为空，UI 必须退回 MemberId。
// 2) FILPlayerModel::Party 为 TArray<FILPartyMemberState>，容器原始顺序即入队顺序。
// 3) UILGameSessionSubsystem::GetModel() 为 public 非 UFUNCTION，返回 const 引用，异常时返回静态空模型不崩。
// 4) 战斗侧没有可复用的头像映射表（FindPortraitTexture 是 private 且按路径拼加载），故本页自建 PortraitMap。
// 5) PlayerController 侧上下文字段为 InputContextBeforeQuest / CurrentInputContext，菜单上下文字面量为 "Menu"。

#pragma once

#include "CoreMinimal.h"
#include "UI/ILUserWidgetBase.h"
#include "ILPartyWidget.generated.h"

class UButton;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UILPartyEntry;

/** 关闭请求（由 PlayerController 订阅后决定输入上下文回退）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FILOnPartyPageCloseRequested);

/**
 * 队伍页面：主角 + 当前在队同伴，每条显示头像、名字与 HP/SAN 条。
 * 常驻视口 + 显隐（与任务页/对话页一致）；数据唯一来源是 GetSession()->GetModel()，本类不写任何会话状态。
 */
UCLASS()
class UILPartyWidget : public UILUserWidgetBase
{
	GENERATED_BODY()

public:
	/** 关闭请求：关闭按钮点击时广播，输入模式切换由 PlayerController 统一处理。 */
	UPROPERTY(BlueprintAssignable, Category = "Party")
	FILOnPartyPageCloseRequested OnCloseRequested;

	/** 刷新列表并显示页面。 */
	UFUNCTION(BlueprintCallable, Category = "Party")
	void ShowPartyPage();

	/** 隐藏页面（不销毁、不重建）。 */
	UFUNCTION(BlueprintCallable, Category = "Party")
	void HidePartyPage();

	/**
	 * 页面是否正在显示。
	 * @return 可见返回 true（Collapsed / Hidden 均视为关闭）
	 */
	UFUNCTION(BlueprintPure, Category = "Party")
	bool IsPartyPageVisible() const;

	/** 清空列表并按「主角第一条 + 入队顺序」重建全部条目。 */
	UFUNCTION(BlueprintCallable, Category = "Party")
	void RefreshPartyPage();

protected:
	virtual void NativeConstruct() override;

	/** 关闭按钮回调：只广播 OnCloseRequested。 */
	UFUNCTION()
	void HandleCloseClicked();

	/** 列表容器（建议在 WBP 放置；为空时记 Warning 并跳过刷新）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> MemberList;

	/** 关闭按钮（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	/** 页面标题（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	/** 空态提示文案「尚无同伴加入」（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EmptyHintText;

	/** 行控件类；未配置时退化为纯文本行，保证零资产也能验收。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UILPartyEntry> PartyEntryClass;

	/** 主角显示名（留空时运行期回落为「调查员」，避免在 CDO 构造期创建本地化文本）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	FText PlayerDisplayName;

	/** 主角头像（可选）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TObjectPtr<UTexture2D> PlayerPortrait;

	/** NPC 头像映射：key 必须与 FILPartyMemberState::MemberId 完全一致（区分大小写）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TMap<FName, TObjectPtr<UTexture2D>> PortraitMap;

private:
	/**
	 * 向列表追加一行。
	 * @param InName       显示名
	 * @param InPortrait   头像纹理（可空）
	 * @param InHPPercent  HP 百分比 0-1；小于 0 表示不显示该条
	 * @param InSANPercent SAN 百分比 0-1；小于 0 表示不显示该条
	 * @param InStatus     状态文案（可空）
	 * @param bInNameRed   名字是否标红
	 */
	void AddEntryRow(const FText& InName, UTexture2D* InPortrait,
		float InHPPercent, float InSANPercent, const FText& InStatus, bool bInNameRed);
};