// 任务系统静态查询库：把「主线进度计算」与「支线状态判定」收敛成无 UI 依赖的纯函数。
// 之所以独立于 Widget：这些逻辑需要被单元测试直接调用，且 Widget 会随关卡重建而重新创建。

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Quest/ILQuestTypes.h"
#include "ILQuestLibrary.generated.h"

class UDataTable;
class UILGameSessionSubsystem;

/**
 * 任务系统静态查询库。
 * 全部为无状态纯函数，不持有资产引用，便于单元测试。
 */
UCLASS()
class UILQuestLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 从节点 ID 提取幕前缀（首个 '_' 之前的部分）。
	 * @param InNodeId 对话节点 ID（如 Home_Diary_Entry）
	 * @return 幕前缀（如 Home）；空 ID 返回 NAME_None
	 */
	static FName GetActPrefixFromNodeId(FName InNodeId);

	/**
	 * 幕前缀转中文显示名。
	 * @param InActPrefix 幕前缀（Prologue/Dock/Tavern/Home/Warehouse）
	 * @return 中文显示名（如「第三幕 · 内森住所」）；未命中返回前缀原文
	 */
	static FText GetActDisplayName(FName InActPrefix);

	/**
	 * 幕前缀在剧情顺序中的序号。
	 * @param InActPrefix 幕前缀
	 * @return 0 起始序号；未命中返回 INDEX_NONE
	 */
	static int32 GetActOrder(FName InActPrefix);

	/**
	 * 计算单条任务在给定进度下的状态。
	 * 判定优先级：完成旗标 → 完成节点 → 解锁节点。
	 * 解锁节点留空表示「进入所属幕即视为已接取」——支线不必等玩家触碰 NPC 就会出现在未完成列表。
	 * @param InRow          任务表行
	 * @param InVisitedNodes 已访问节点集合
	 * @param InHasFlag      旗标查询回调（用于 CompleteFlag）
	 * @return 任务状态
	 */
	static EILQuestState ResolveQuestState(
		const FILQuestRow& InRow,
		const TSet<FName>& InVisitedNodes,
		TFunctionRef<bool(FName)> InHasFlag);

	/**
	 * 生成主线进度描述文本。
	 * @param InSession       会话子系统（提供访问记录）
	 * @param InDialogueTable 对话表（用于统计幕内节点总数，可为空）
	 * @return 形如「第一章 · 第三幕 · 内森住所　（进度 18/26）」；无访问记录时返回「第一章 · 尚未开始」
	 */
	static FText BuildMainProgressText(
		const UILGameSessionSubsystem* InSession,
		const UDataTable* InDialogueTable);

	/**
	 * 采集任务视图条目（只收集支线，主线由 BuildMainProgressText 单独表达）。
	 * @param InQuestTable      任务表（为空则使用内置回退数据）
	 * @param InSession         会话子系统
	 * @param bInOnlyCurrentAct 为 true 时只保留当前幕（用于「已解锁支线」区）
	 * @param bInOnlyCompleted  为 true 时只保留已完成（用于「已完成支线」区）
	 * @return 已排除未解锁项、按幕序与名称排序后的条目
	 */
	static TArray<FILQuestViewEntry> CollectQuestEntries(
		const UDataTable* InQuestTable,
		const UILGameSessionSubsystem* InSession,
		bool bInOnlyCurrentAct,
		bool bInOnlyCompleted);

	/**
	 * 内置回退任务表（CSV 尚未导入时使用）。
	 * 与 DT_Quests_Source.csv 使用同一份真实节点 ID，避免两处数据漂移。
	 * @return 三条已实现支线的静态条目
	 */
	static const TArray<FILQuestRow>& GetFallbackQuestRows();
};