// 任务列表单行控件。
// 设计前提：本控件不认识会话子系统，只负责按外部传入的条目刷新显示，保持 UI 不反向写数据的单向数据流。

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Quest/ILQuestTypes.h"
#include "ILQuestEntry.generated.h"

class UImage;
class UTextBlock;

/**
 * 任务列表单行控件。
 * 由 UILQuestWidget 按条目数量动态创建；控件本身不持有任何运行时状态。
 */
UCLASS()
class UILQuestEntry : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * 用一条任务视图数据刷新本行。
	 * 可选控件缺失时自动跳过对应表现，不影响必填的任务名显示。
	 * @param InEntry 任务视图条目（含显示名、描述、状态）
	 */
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void SetupEntry(const FILQuestViewEntry& InEntry);

	/**
	 * 状态转显示文本（供本行与父页面共用，避免两处文案不一致）。
	 * @param InState 任务状态
	 * @return 形如「【未完成】」的文本
	 */
	static FText GetStateText(EILQuestState InState);

protected:
	/** 任务名（必填：最小 WBP 只需放这一个控件即可工作）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> QuestNameText;

	/** 任务描述（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> QuestDescText;

	/** 状态文本「【未完成】/【已完成】」（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> QuestStateText;

	/** 状态色块（可选：用颜色区分状态，不依赖任何美术资源）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> QuestStateBar;
};