#include "Runtime/ILGameModeBase.h"

#include "Data/ILDataTypes.h"
#include "Engine/DataTable.h"
#include "Kismet/GameplayStatics.h"
#include "Runtime/ILGameInstance.h"
#include "Subsystems/ILDialogueRunner.h"
#include "Subsystems/ILGameSessionSubsystem.h"

AILGameModeBase::AILGameModeBase()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AILGameModeBase::BeginPlay()
{
	Super::BeginPlay();

	// 会话子系统：周目数据与委托广播的中枢
	UILGameInstance* ILGameInst = Cast<UILGameInstance>(GetGameInstance());
	Session = ILGameInst ? ILGameInst->GetSession() : nullptr;
	if (Session == nullptr)
	{
		return;
	}

	// 历史存档补偿：剧情标记已置但队伍里缺少对应成员时补入队。
	// 早期对话只 SetFlag 未配 RecruitPartyMemberId，Party 会是空的，
	// 导致遭遇表配置的 ParticipantMemberIds 匹配不到、队友无法参战。
	// AddPartyMember 自身幂等（已在队中直接返回 false，不重置 HP/SAN）。
	// 注意：伊莱亚斯(Elias) 目前在对话表里没有对应标记，暂不纳入补偿，待策划补标记后再加一行。
	struct FPartyRecruitRule
	{
		FName RequiredFlag;
		FName MemberId;
	};
	const FPartyRecruitRule RecruitRules[] = {
		{ FName(TEXT("MargaretJoined")), FName(TEXT("Margaret")) },
		{ FName(TEXT("RuthArrived")), FName(TEXT("Ruth")) },
	};
	for (const FPartyRecruitRule& Rule : RecruitRules)
	{
		if (Session->HasFlag(Rule.RequiredFlag))
		{
			Session->AddPartyMember(Rule.MemberId);
		}
	}

	// 按场景表初始化步数段（限步开关、步数池、线索计数）
	if (SceneTable != nullptr && !SceneId.IsNone())
	{
		if (const FILSceneRow* SceneRow = SceneTable->FindRow<FILSceneRow>(SceneId, TEXT("GameModeBeginPlay")))
		{
			Session->BeginScene(*SceneRow, SceneId);
		}
	}

	// 每关新建对话运行器并绑定数据表（状态不跨关携带，降低脏状态风险）
	if (DialogueRunner == nullptr)
	{
		DialogueRunner = NewObject<UILDialogueRunner>(this);
		DialogueRunner->Initialize(DialogueTable, ClueTable, Session);

		// 读档恢复：把一次性选项与检定种子注入本关新运行器（一次性消费）
		if (ILGameInst != nullptr && ILGameInst->HasPendingRunnerState())
		{
			DialogueRunner->RestoreState(ILGameInst->GetPendingUsedChoiceIds(), ILGameInst->GetPendingRollSeed());
			ILGameInst->ClearPendingRunnerState();

			// 跨关卡读档：装配完成后从检查点自动恢复对话（原地读档由既有调用方处理）
			if (ILGameInst->ConsumePendingCheckpointResume())
			{
				ResumeFromCheckpoint();
			}
		}
	}

	// 剧情消失复现：只重放「本关卡」的记录，避免跨关卡把同名 Tag 的 NPC 一并销毁
	if (ILGameInst != nullptr)
	{
		const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, /*bRemovePrefixString=*/true);
		TSet<FName> TagsForThisLevel;
		ILGameInst->GetDespawnedActorTagsForLevel(FName(*LevelName), TagsForThisLevel);

		for (const FName Tag : TagsForThisLevel)
		{
			TArray<AActor*> Targets;
			UGameplayStatics::GetAllActorsWithTag(this, Tag, Targets);
			for (AActor* Target : Targets)
			{
				Target->Destroy();
			}
		}
	}

	// 场景入场旁白：查表后广播，PC 侧延迟到黑屏淡入结束再播放
	RequestSceneNarrations(SceneId);
}

void AILGameModeBase::StartDialogue(FName StartNodeId)
{
	if (DialogueRunner == nullptr)
	{
		return;
	}

	// 入口重定向：按剧情标记改走另一个节点，实现「首次看开场、之后直接进选项」，
	// 避免为此在每个 NPC 蓝图里连 HasFlag + Select 条件分支
	FName ResolvedNodeId = StartNodeId;
	if (Session != nullptr)
	{
		for (const FILDialogueRedirect& Redirect : DialogueRedirects)
		{
			if (Redirect.FromNodeId == StartNodeId
				&& !Redirect.ToNodeId.IsNone()
				&& !Redirect.RequiredFlag.IsNone()
				&& Session->HasFlag(Redirect.RequiredFlag))
			{
				ResolvedNodeId = Redirect.ToNodeId;
				break;
			}
		}
	}

	DialogueRunner->StartAt(ResolvedNodeId);
}

bool AILGameModeBase::ResumeFromCheckpoint()
{
	// 读档后从 GameInstance 检查点恢复；对话未经过任何检查点时静默提示
	UILGameInstance* ILGameInst = Cast<UILGameInstance>(GetGameInstance());
	const FName CheckpointId = ILGameInst ? ILGameInst->CurrentCheckpointNodeId : NAME_None;
	if (CheckpointId.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[IL] ResumeFromCheckpoint：无检查点（对话尚未经过 bIsCheckpoint 节点），忽略"));
		return false;
	}
	if (DialogueRunner == nullptr)
	{
		return false;
	}
	DialogueRunner->StartAt(CheckpointId);
	return true;
}

void AILGameModeBase::FinishRun(FName EndingId)
{
	if (Session != nullptr)
	{
		Session->FinishRun(EndingId);
	}
}

void AILGameModeBase::RequestSceneNarrations(FName InSceneId)
{
	// 表未配置 = 功能未启用：静默返回，不产生错误刷屏
	if (InSceneId.IsNone() || SceneNarrationTable.IsNull())
	{
		return;
	}

	UDataTable* Table = SceneNarrationTable.LoadSynchronous();
	if (Table == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("[IL] SceneNarrationTable 加载失败：%s"), *SceneNarrationTable.ToString());
		return;
	}

	// 收集本场景旁白后按 Order 稳定排序（Sort 不稳定，同 Order 会乱序）
	TArray<const FILNarrationRow*> Matches;
	for (const TPair<FName, uint8*>& Pair : Table->GetRowMap())
	{
		const FILNarrationRow* Row = reinterpret_cast<const FILNarrationRow*>(Pair.Value);
		if (Row != nullptr && Row->SceneId == InSceneId && !Row->Text.IsEmpty())
		{
			Matches.Add(Row);
		}
	}
	Matches.StableSort([](const FILNarrationRow& A, const FILNarrationRow& B)
	{
		return A.Order < B.Order;
	});

	// 空结果不广播：避免 PC 侧白白清场
	if (Matches.Num() == 0 || Session == nullptr)
	{
		return;
	}

	TArray<FText> Lines;
	Lines.Reserve(Matches.Num());
	for (const FILNarrationRow* Row : Matches)
	{
		Lines.Add(Row->Text);
	}
	Session->BroadcastSceneNarrations(Lines);
}
