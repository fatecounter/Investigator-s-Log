// 任务系统静态查询库实现。
// 该文件不依赖任何 UI 类，便于在单元测试中直接调用（测试不启动世界与 UMG）。

#include "Quest/ILQuestLibrary.h"

#include "Engine/DataTable.h"
#include "Subsystems/ILGameSessionSubsystem.h"

namespace
{
	/** 幕前缀与显示名的静态映射项（只存 TCHAR* 而非 FText，避免静态初始化期构造本地化对象）。 */
	struct FActMeta
	{
		FName Prefix;
		const TCHAR* DisplayName;
	};

	/**
	 * 幕序表：数组顺序即剧情推进顺序，主线进度与排序都依赖它。
	 * 与对话节点名前缀严格对应（Prologue_/Dock_/Tavern_/Home_/Warehouse_）。
	 */
	const TArray<FActMeta>& GetActMetas()
	{
		static const TArray<FActMeta> Metas = {
			{ FName(TEXT("Prologue")),  TEXT("序幕 · 海上") },
			{ FName(TEXT("Dock")),      TEXT("第一幕 · 码头") },
			{ FName(TEXT("Tavern")),    TEXT("第二幕 · 海雾酒馆") },
			{ FName(TEXT("Home")),      TEXT("第三幕 · 内森住所") },
			{ FName(TEXT("Warehouse")), TEXT("第四幕 · 仓库") },
		};
		return Metas;
	}
}

FName UILQuestLibrary::GetActPrefixFromNodeId(FName InNodeId)
{
	if (InNodeId.IsNone())
	{
		return NAME_None;
	}

	const FString IdString = InNodeId.ToString();
	int32 UnderscoreIndex = INDEX_NONE;
	if (!IdString.FindChar(TEXT('_'), UnderscoreIndex))
	{
		// 无下划线的 Id 没有幕语义，整串返回由调用方按未命中处理
		return InNodeId;
	}
	if (UnderscoreIndex <= 0)
	{
		return NAME_None;
	}
	return FName(*IdString.Left(UnderscoreIndex));
}

FText UILQuestLibrary::GetActDisplayName(FName InActPrefix)
{
	for (const FActMeta& Meta : GetActMetas())
	{
		if (Meta.Prefix == InActPrefix)
		{
			return FText::FromString(Meta.DisplayName);
		}
	}
	return FText::FromName(InActPrefix);
}

int32 UILQuestLibrary::GetActOrder(FName InActPrefix)
{
	const TArray<FActMeta>& Metas = GetActMetas();
	for (int32 Index = 0; Index < Metas.Num(); ++Index)
	{
		if (Metas[Index].Prefix == InActPrefix)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

EILQuestState UILQuestLibrary::ResolveQuestState(
	const FILQuestRow& InRow,
	const TSet<FName>& InVisitedNodes,
	TFunctionRef<bool(FName)> InHasFlag)
{
	// 完成判定优先：读档或中途进入支线时解锁节点可能未被记录，但完成状态不能因此丢失
	if (!InRow.CompleteFlag.IsNone() && InHasFlag(InRow.CompleteFlag))
	{
		return EILQuestState::Completed;
	}
	if (!InRow.CompleteNodeId.IsNone() && InVisitedNodes.Contains(InRow.CompleteNodeId))
	{
		return EILQuestState::Completed;
	}

	// 解锁节点留空 = 剧情上本来就存在、开局即视为已接取的支线
	if (InRow.UnlockNodeId.IsNone())
	{
		return EILQuestState::Active;
	}
	return InVisitedNodes.Contains(InRow.UnlockNodeId) ? EILQuestState::Active : EILQuestState::Locked;
}

FText UILQuestLibrary::BuildMainProgressText(
	const UILGameSessionSubsystem* InSession,
	const UDataTable* InDialogueTable)
{
	if (InSession == nullptr)
	{
		return FText::FromString(TEXT("第一章 · 尚未开始"));
	}

	// 当前幕由「最近到达的节点」推导：不依赖 Runner 的私有 CurrentNodeId，避免与对话层耦合
	const FName CurrentAct = GetActPrefixFromNodeId(InSession->GetLastVisitedNodeId());
	if (CurrentAct.IsNone())
	{
		return FText::FromString(TEXT("第一章 · 尚未开始"));
	}

	const FString ActName = GetActDisplayName(CurrentAct).ToString();

	// 对话表未绑定时退化为只显示幕名：数据源缺失也不能让面板出现空白
	if (InDialogueTable == nullptr)
	{
		return FText::FromString(FString::Printf(TEXT("第一章 · %s"), *ActName));
	}

	int32 TotalInAct = 0;
	int32 VisitedInAct = 0;
	for (const FName& RowName : InDialogueTable->GetRowNames())
	{
		if (GetActPrefixFromNodeId(RowName) != CurrentAct)
		{
			continue;
		}
		++TotalInAct;
		if (InSession->WasNodeVisited(RowName))
		{
			++VisitedInAct;
		}
	}

	if (TotalInAct <= 0)
	{
		return FText::FromString(FString::Printf(TEXT("第一章 · %s"), *ActName));
	}
	return FText::FromString(FString::Printf(TEXT("第一章 · %s　（进度 %d/%d）"), *ActName, VisitedInAct, TotalInAct));
}

TArray<FILQuestViewEntry> UILQuestLibrary::CollectQuestEntries(
	const UDataTable* InQuestTable,
	const UILGameSessionSubsystem* InSession,
	bool bInOnlyCurrentAct,
	bool bInOnlyCompleted)
{
	TArray<FILQuestViewEntry> Result;
	if (InSession == nullptr)
	{
		return Result;
	}

	const FName CurrentAct = GetActPrefixFromNodeId(InSession->GetLastVisitedNodeId());
	const TSet<FName>& VisitedNodes = InSession->VisitedNodeIds;
	auto HasFlag = [InSession](FName InFlag) { return InSession->HasFlag(InFlag); };

	// 单行过滤器：DataTable 与回退数据共用同一套判定，避免两套逻辑漂移
	auto AppendRow = [&](FName InQuestId, const FILQuestRow& InRow)
	{
		// 主线不进支线列表：主线进度由 BuildMainProgressText 单独表达
		if (InRow.Kind != EILQuestKind::Side)
		{
			return;
		}

		const EILQuestState State = ResolveQuestState(InRow, VisitedNodes, HasFlag);
		if (State == EILQuestState::Locked)
		{
			return;
		}
		if (bInOnlyCompleted && State != EILQuestState::Completed)
		{
			return;
		}
		// 幕未知（尚未访问任何节点）时不做幕过滤，避免刚开局时列表全空
		if (bInOnlyCurrentAct && !CurrentAct.IsNone() && InRow.ActPrefix != CurrentAct)
		{
			return;
		}

		FILQuestViewEntry Entry;
		Entry.QuestId = InQuestId;
		Entry.DisplayName = InRow.DisplayName;
		Entry.Description = InRow.Description;
		Entry.State = State;
		Entry.ActPrefix = InRow.ActPrefix;
		Result.Add(Entry);
	};

	if (InQuestTable != nullptr)
	{
		for (const TPair<FName, uint8*>& Pair : InQuestTable->GetRowMap())
		{
			const FILQuestRow* Row = reinterpret_cast<const FILQuestRow*>(Pair.Value);
			if (Row != nullptr)
			{
				AppendRow(Pair.Key, *Row);
			}
		}
	}
	else
	{
		const TArray<FILQuestRow>& Fallback = GetFallbackQuestRows();
		for (int32 Index = 0; Index < Fallback.Num(); ++Index)
		{
			// 回退数据没有行名，用稳定序号生成 Id，保证同一局内多次刷新时 Id 一致
			AppendRow(FName(*FString::Printf(TEXT("Fallback_Side_%d"), Index)), Fallback[Index]);
		}
	}

	// 先按剧情幕序、同幕内按名称排序，保证每次打开面板的顺序稳定可预期
	Result.Sort([](const FILQuestViewEntry& A, const FILQuestViewEntry& B)
	{
		const int32 OrderA = GetActOrder(A.ActPrefix);
		const int32 OrderB = GetActOrder(B.ActPrefix);
		if (OrderA != OrderB)
		{
			return OrderA < OrderB;
		}
		return A.DisplayName.ToString() < B.DisplayName.ToString();
	});

	return Result;
}

const TArray<FILQuestRow>& UILQuestLibrary::GetFallbackQuestRows()
{
	// 与 Content/Data/DT_Quests_Source.csv 保持同一份数据，避免两处漂移。
	// 解锁节点一律留空：支线不等玩家触碰 NPC，进入所属幕即出现在「未完成」列表中
	static const TArray<FILQuestRow> Fallback = []()
	{
		TArray<FILQuestRow> Rows;

		FILQuestRow Witness;
		Witness.DisplayName = FText::FromString(TEXT("雾中的目击者"));
		Witness.Description = FText::FromString(TEXT("码头的老水手似乎看见了什么"));
		Witness.Kind = EILQuestKind::Side;
		Witness.ActPrefix = FName(TEXT("Dock"));
		Witness.CompleteNodeId = FName(TEXT("Dock_Q11_End"));
		Rows.Add(Witness);

		FILQuestRow Drinker;
		Drinker.DisplayName = FText::FromString(TEXT("可疑的酒客"));
		Drinker.Description = FText::FromString(TEXT("酒馆里那个一直盯着你的人"));
		Drinker.Kind = EILQuestKind::Side;
		Drinker.ActPrefix = FName(TEXT("Tavern"));
		Drinker.CompleteNodeId = FName(TEXT("Tavern_Q13_End"));
		Rows.Add(Drinker);

		FILQuestRow Archive;
		Archive.DisplayName = FText::FromString(TEXT("被撕掉的档案页"));
		Archive.Description = FText::FromString(TEXT("内森的档案被人撕走了一页"));
		Archive.Kind = EILQuestKind::Side;
		Archive.ActPrefix = FName(TEXT("Tavern"));
		Archive.CompleteNodeId = FName(TEXT("Tavern_Q22_End"));
		Rows.Add(Archive);

		return Rows;
	}();
	return Fallback;
}