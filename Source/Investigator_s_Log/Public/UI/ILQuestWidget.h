// 任务页面：主线进度 + 当前幕已解锁支线 + 已完成支线（跨幕保留）。
// 继承 UILUserWidgetBase，复用其 GetSession / SetUIInputMode / 订阅生命周期约定。

#pragma once

#include "CoreMinimal.h"
#include "UI/ILUserWidgetBase.h"
#include "Quest/ILQuestTypes.h"
#include "UI/ILQuestEntry.h"
#include "ILQuestWidget.generated.h"

class UButton;
class UDataTable;
class UTextBlock;
class UVerticalBox;

/**
 * 任务页面。
 * 三块区域：主线进度文本、当前幕已解锁支线列表、已完成支线列表。
 * 全部控件用 BindWidget/BindWidgetOptional 绑定，WBP 只负责摆位置，逻辑不落蓝图。
 */
UCLASS()
class UILQuestWidget : public UILUserWidgetBase
{
	GENERATED_BODY()

public:
	/** 打开页面并刷新内容。 */
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void ShowQuestPage();

	/** 关闭页面（常驻视口 + 显隐，与对话/战斗面板同一惯例）。 */
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void HideQuestPage();

	/**
	 * 页面是否正在显示。
	 * @return 可见返回 true（Collapsed/Hidden 均视为关闭）
	 */
	UFUNCTION(BlueprintPure, Category = "Quest")
	bool IsQuestPageVisible() const;

	/**
	 * 注入对话表（用于统计当前幕节点总数，可为空）。
	 * @param InTable 对话表，生命周期由 PlayerController 持有
	 */
	void SetDialogueTable(UDataTable* InTable) { DialogueTable = InTable; }

	/**
	 * 注入任务表（可为空，为空时使用 UILQuestLibrary 内置回退数据）。
	 * @param InTable 任务表，生命周期由 PlayerController 持有
	 */
	void SetQuestTable(UDataTable* InTable) { QuestTable = InTable; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void SubscribeSession() override;
	virtual void UnsubscribeSession() override;

	/** 重新构建三块区域的内容（每次都从会话子系统现取，不缓存跨关卡状态）。 */
	void RefreshQuestPage();

	/** 关闭按钮回调。 */
	UFUNCTION()
	void HandleCloseClicked();

	/**
	 * 对话推进到新节点：页面可见时刷新，让已完成支线即时归位。
	 * @param NodeId 新节点 ID（本函数不依赖具体值，仅作为刷新信号）
	 */
	UFUNCTION()
	void HandleDialogueNodeChanged(FName NodeId);

	/** 主线进度文本（必填）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> MainProgressText;

	/** 当前幕已解锁支线容器（必填）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> SideQuestList;

	/** 已完成支线容器（必填）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> CompletedQuestList;

	/** 页面标题（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	/** 关闭按钮（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	/** 行控件类；为空时退化为动态 TextBlock 行，保证最小 WBP 配置也能看到内容。 */
	UPROPERTY(EditDefaultsOnly, Category = "Quest")
	TSubclassOf<UILQuestEntry> QuestEntryClass;

	/** 对话表（统计幕内节点总数用）。 */
	UPROPERTY(Transient)
	TObjectPtr<UDataTable> DialogueTable;

	/** 任务表。 */
	UPROPERTY(Transient)
	TObjectPtr<UDataTable> QuestTable;

private:
	/**
	 * 清空容器并按条目重建列表。
	 * @param InContainer 目标容器
	 * @param InEntries   已过滤排序的条目
	 * @param InEmptyHint 列表为空时显示的提示文案
	 */
	void RebuildList(UVerticalBox* InContainer, const TArray<FILQuestViewEntry>& InEntries, const FText& InEmptyHint);
};