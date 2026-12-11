// 队伍页面：用 WBP 预置的固定卡片槽位展示主角与已入队同伴。
//
// 设计要点（重构结论，维护时以此为准）：
// 1) 不再运行时动态创建行，也不依赖任何列表容器 —— 位置与尺寸完全由 WBP 里摆的控件决定；
// 2) C++ 只做两件事：按 MemberId 判断该槽位是否可见、把数据填进槽位；
// 3) 全部槽位均为 BindWidgetOptional：WBP 少放一张卡片不会编译报错，只是该成员不显示。
//
// [Party] 数据来源与事实：
// - FILPartyMemberState 定义于 Public/Core/ILPartyState.h（经 Core/ILPlayerModel.h 间接包含），
//   字段含 MemberId / DisplayName / CurrentHP / MaxHP / CurrentSAN / MaxSAN / bIsBroken / bIsBetrayed / bIsGone；
// - FILPlayerModel::Party 为 TArray<FILPartyMemberState>；
// - UILGameSessionSubsystem::GetModel() 为 public 非 UFUNCTION，返回 const 引用，异常时返回静态空模型不崩；
// - 合法队友 ID 仅 Margaret / Elias / Ruth（见 ILGameSessionSubsystem.cpp 的 AddPartyMember）。

#pragma once

#include "CoreMinimal.h"
#include "UI/ILUserWidgetBase.h"
#include "ILPartyWidget.generated.h"

class UButton;
class UTextBlock;
class UTexture2D;
class UILPartyEntry;

/** 关闭请求（由 PlayerController 订阅后决定输入上下文回退）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FILOnPartyPageCloseRequested);

/**
 * 队伍页面：主角 + 当前在队同伴，每个成员对应 WBP 里一个预置的卡片槽位。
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

	/** 刷新各槽位内容与显隐后显示页面。 */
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

	/** 按当前队伍数据刷新四个槽位：可见性 + 名字/头像/HP/SAN 条。 */
	UFUNCTION(BlueprintCallable, Category = "Party")
	void RefreshPartyPage();

protected:
	virtual void NativeConstruct() override;

	/** 关闭按钮回调：只广播 OnCloseRequested。 */
	UFUNCTION()
	void HandleCloseClicked();

	/** 主角卡片槽位（WBP 里放一个 WBP_PartyEntry，变量名必须精确为 PlayerEntry）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UILPartyEntry> PlayerEntry;

	/** 玛格丽特槽位：未入队时整卡隐藏。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UILPartyEntry> PartyEntry_Margaret;

	/** 伊莱亚斯槽位：未入队时整卡隐藏。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UILPartyEntry> PartyEntry_Elias;

	/** 露丝槽位：未入队时整卡隐藏。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UILPartyEntry> PartyEntry_Ruth;

	/** 关闭按钮（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	/** 页面标题（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	/** 空态提示文案「尚无同伴加入」（可选；队伍里还没有 NPC 时显示）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EmptyHintText;

	/** 主角显示名（留空时运行期回落为「调查员」，避免在 CDO 构造期创建本地化文本）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	FText PlayerDisplayName;

	/** 主角头像（可选）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TObjectPtr<UTexture2D> PlayerPortrait;

	/** NPC 头像映射：key 必须与 FILPartyMemberState::MemberId 完全一致（区分大小写）。 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TMap<FName, TObjectPtr<UTexture2D>> PortraitMap;
};
