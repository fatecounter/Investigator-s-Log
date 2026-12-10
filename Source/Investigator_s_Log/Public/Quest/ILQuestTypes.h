// 任务系统数据类型定义。
// 说明：任务清单是只读的静态数据（来自策划案与对话数据），运行时状态不写回本文件定义的行结构。

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ILQuestTypes.generated.h"

/** 任务类型：主线 / 支线。 */
UENUM(BlueprintType)
enum class EILQuestKind : uint8
{
	/** 主线任务，用于描述剧情推进到哪一步。 */
	Main UMETA(DisplayName = "主线"),
	/** 支线任务，可解锁、可完成。 */
	Side UMETA(DisplayName = "支线")
};

/**
 * 任务运行时状态。
 * 由「已访问节点集合 + 旗标」推导得出，不持久化到任务表。
 */
UENUM(BlueprintType)
enum class EILQuestState : uint8
{
	/** 未满足解锁条件，任务页面不显示该条。 */
	Locked UMETA(DisplayName = "未解锁"),
	/** 已解锁但尚未完成。 */
	Active UMETA(DisplayName = "进行中"),
	/** 已完成。 */
	Completed UMETA(DisplayName = "已完成")
};

/**
 * 任务清单表行（DataTable 行名即 QuestId）。
 * 静态描述来自策划案与对话数据，运行时不写回本表。
 */
USTRUCT(BlueprintType)
struct FILQuestRow : public FTableRowBase
{
	GENERATED_BODY()

	/** 任务显示名（取策划案/对话数据原文，如「雾中的目击者」）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FText DisplayName;

	/** 一句话描述，用于任务列表的副标题。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FText Description;

	/** 任务类型（主线 / 支线）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	EILQuestKind Kind = EILQuestKind::Side;

	/** 归属幕的节点前缀（Prologue/Dock/Tavern/Home/Warehouse）；主线行可留空。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FName ActPrefix;

	/** 解锁判定节点：该节点被访问过即视为已解锁；留空表示进入所属幕即视为已接取（未完成支线会提前出现在列表中）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FName UnlockNodeId;

	/** 完成判定节点：该节点被访问过即视为已完成。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FName CompleteNodeId;

	/** 备选完成判定旗标（留空则只用 CompleteNodeId 判定）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FName CompleteFlag;
};

/**
 * 供 UI 渲染的运行时条目（由 UILQuestLibrary 组装）。
 * 只承载显示所需数据，不持有任务表引用。
 */
USTRUCT(BlueprintType)
struct FILQuestViewEntry
{
	GENERATED_BODY()

	/** 任务 Id（即任务表行名）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName QuestId;

	/** 任务显示名。 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FText DisplayName;

	/** 任务描述。 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FText Description;

	/** 当前状态（未解锁条目不会进入视图列表）。 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	EILQuestState State = EILQuestState::Locked;

	/** 归属幕前缀，用于按当前幕筛选。 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName ActPrefix;
};