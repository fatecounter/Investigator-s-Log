#include "Subsystems/ILDialogueRunner.h"

#include "Core/ILCheckSystem.h"
#include "Core/ILCombatSystem.h"
#include "Data/ILGameSettings.h"
#include "Engine/DataTable.h"
#include "Runtime/ILGameInstance.h"
#include "Runtime/ILGameModeBase.h"
#include "Subsystems/ILGameSessionSubsystem.h"

void UILDialogueRunner::Initialize(UDataTable* InDialogueTable, UDataTable* InClueTable, UILGameSessionSubsystem* InSession)
{
	DialogueTable = InDialogueTable;
	ClueTable = InClueTable;
	Session = InSession;
	CurrentNodeId = NAME_None;
	bWaitingForRoll = false;
	UsedChoiceIds.Reset();
	// 独立随机化种子；RestoreState 注入存档种子后检定序列可复现
	RollStream.Initialize(FMath::Rand());
}

void UILDialogueRunner::RestoreState(const TSet<FName>& InUsedChoiceIds, int32 InSeed)
{
	// 读档恢复：一次性选项与检定种子来自存档快照（GameMode 装配本关运行器后调用）
	UsedChoiceIds = InUsedChoiceIds;
	RollStream.Initialize(InSeed);
}

void UILDialogueRunner::StartAt(FName NodeId)
{
	EnterNode(NodeId);
}

void UILDialogueRunner::Advance()
{
	if (bWaitingForRoll || bCombatPending)
	{
		return;
	}
	FILDialogueNode Node;
	if (!GetCurrentNode(Node))
	{
		return;
	}
	// 带选项的节点必须显式选择，线性推进仅对无选项节点生效
	if (Node.Choices.Num() > 0)
	{
		return;
	}
	// 收尾节点（NextNodeId 为 None）：EnterNode 走空节点分支广播 None，
	// PC 据此收起对话并切回探索态——修复「对话结束卡死界面」
	EnterNode(Node.NextNodeId);
}

bool UILDialogueRunner::GetCurrentNode(FILDialogueNode& OutNode) const
{
	if (DialogueTable == nullptr || CurrentNodeId.IsNone())
	{
		return false;
	}
	const FILDialogueNode* FoundNode = DialogueTable->FindRow<FILDialogueNode>(CurrentNodeId, TEXT("GetCurrentNode"), true);
	if (FoundNode == nullptr)
	{
		return false;
	}
	OutNode = *FoundNode;
	return true;
}

TArray<FILDialogueChoice> UILDialogueRunner::GetAvailableChoices() const
{
	FILDialogueNode Node;
	return GetCurrentNode(Node) ? Node.Choices : TArray<FILDialogueChoice>();
}

bool UILDialogueRunner::IsChoiceEnabled(const FILDialogueChoice& Choice) const
{
	if (Session == nullptr)
	{
		return false;
	}
	const FILPlayerModel& Model = Session->GetModel();
	// 前置线索未持有 → 置灰（信息缺失下的抉择设计：灰选项可见但不可点）
	if (!Choice.RequiredClueId.IsNone() && !Model.Investigation.HasClue(Choice.RequiredClueId))
	{
		return false;
	}
	// 多线索前置：任一缺失即置灰（用于「多个搜查点全部完成后才解锁」的门控）
	for (const FName& ClueId : Choice.RequiredClueIds)
	{
		if (!ClueId.IsNone() && !Model.Investigation.HasClue(ClueId))
		{
			return false;
		}
	}
	// 前置剧情标记不满足 → 置灰
	if (!Choice.RequiredFlag.IsNone() && !Model.Flags.Contains(Choice.RequiredFlag))
	{
		return false;
	}
	// 一次性选项已使用 → 置灰，防止重复刷检定拿技能点
	if (Choice.bOnceOnly && !Choice.ChoiceId.IsNone() && UsedChoiceIds.Contains(Choice.ChoiceId))
	{
		return false;
	}
	return true;
}

float UILDialogueRunner::GetChoiceSuccessChance(const FILDialogueChoice& Choice) const
{
	if (Session == nullptr)
	{
		return 0.0f;
	}
	const UILGameSettings* Settings = GetDefault<UILGameSettings>();
	return UILCheckSystem::GetSuccessChance(
		Session->GetPlayerSkillValue(Choice.Skill),
		Choice.Difficulty,
		Settings ? Settings->bUseCriticalSuccess : true,
		Settings ? Settings->CriticalFailureMin : 96);
}

void UILDialogueRunner::SelectChoice(int32 ChoiceIndex)
{
	if (bWaitingForRoll || bCombatPending || Session == nullptr)
	{
		return;
	}
	const TArray<FILDialogueChoice> Choices = GetAvailableChoices();
	if (!Choices.IsValidIndex(ChoiceIndex))
	{
		return;
	}
	const FILDialogueChoice& Choice = Choices[ChoiceIndex];
	if (!IsChoiceEnabled(Choice))
	{
		return;
	}

	if (Choice.bOnceOnly && !Choice.ChoiceId.IsNone())
	{
		UsedChoiceIds.Add(Choice.ChoiceId);
	}

	// 无检定选项：战斗触发或线性跳转
	if (!Choice.bRequiresCheck)
	{
		// 战斗选项：整场自动结算 → 缓存待决结果 → 广播（战斗面板回放日志后回调 ResolveCombat）
		if (Choice.bTriggerCombat)
		{
			AILGameModeBase* GM = nullptr;
			if (UGameInstance* GameInst = Session->GetGameInstance())
			{
				GM = GameInst->GetWorld() ? Cast<AILGameModeBase>(GameInst->GetWorld()->GetAuthGameMode()) : nullptr;
			}
			const FILCombatEncounterRow* EncRow = (GM && GM->GetCombatEncounterTable())
				? GM->GetCombatEncounterTable()->FindRow<FILCombatEncounterRow>(Choice.CombatEncounterId, TEXT("CombatEncounter"))
				: nullptr;
			if (EncRow == nullptr || EncRow->Enemies.Num() == 0)
			{
				// 遭遇缺失防御：日志点破 + 降级走失败节点，绝不静默卡死
				UE_LOG(LogTemp, Error, TEXT("[IL战斗] 遭遇缺失或为空: %s，降级进入失败节点"), *Choice.CombatEncounterId.ToString());
				EnterNode(Choice.DefeatNodeId.IsNone() ? Choice.FailureNodeId : Choice.DefeatNodeId);
				return;
			}
			// 我方阵容：索引 0 固定为主角；队友按遭遇配置上阵
			TArray<FILCombatantDef> Allies;
			Allies.Add(UILCombatSystem::MakeCombatantFromModel(
				Session->GetModel(), NSLOCTEXT("IL", "PlayerCombatant", "调查员")));
			PendingAllyMemberIds.Reset();

			// 只有未离队、未背叛且未倒地的队友才可能上阵
			auto TryAddAlly = [this, &Allies](const FILPartyMemberState& Member)
			{
				if (Member.bIsGone || Member.bIsBetrayed || Member.CurrentHP <= 0)
				{
					return;
				}
				Allies.Add(UILCombatSystem::MakeAllyFromPartyMember(Member));
				PendingAllyMemberIds.Add(Member.MemberId);
			};

			if (EncRow->ParticipantMemberIds.Num() > 0)
			{
				// 显式名单：按表里顺序上阵；查不到或不可参战的跳过，不阻断战斗
				for (const FName& MemberId : EncRow->ParticipantMemberIds)
				{
					const FILPartyMemberState* Found = nullptr;
					for (const FILPartyMemberState& Member : Session->GetModel().Party)
					{
						if (Member.MemberId == MemberId)
						{
							Found = &Member;
							break;
						}
					}
					if (Found == nullptr)
					{
						UE_LOG(LogTemp, Warning,
							TEXT("[IL战斗] 遭遇 %s 配置的参战队友 %s 不在队伍中，已跳过"),
							*Choice.CombatEncounterId.ToString(), *MemberId.ToString());
						continue;
					}
					TryAddAlly(*Found);
				}
			}
			else if (EncRow->bIncludeAllPartyMembers)
			{
				// 全员上阵：沿用遍历队伍的行为
				for (const FILPartyMemberState& Member : Session->GetModel().Party)
				{
					TryAddAlly(Member);
				}
			}
			// 两者都未配置 = 主角单人战斗（默认行为，符合「不是每场都有队友」）

			TArray<FILCombatantDef> Enemies;
			Enemies.Reserve(EncRow->Enemies.Num());
			for (const FILCombatantDef& Template : EncRow->Enemies)
			{
				Enemies.Add(UILCombatSystem::MakeEnemy(Template));
			}

			// 手动回合制：不再在对话层一次性算完整场，只把阵容与阈值暂存好并广播，
			// 由 PlayerController 侧的演出导演创建会话、按回合推进
			const UILGameSettings* Settings = GetDefault<UILGameSettings>();
			PendingCombatAllies = Allies;
			PendingCombatEnemies = Enemies;
			PendingCombatStream = Session->GetRollStream();
			PendingCombatCriticalSuccessMax = Settings ? Settings->CriticalSuccessMax : 5;
			PendingCombatCriticalFailureMin = Settings ? Settings->CriticalFailureMin : 96;
			PendingVictoryNodeId = Choice.VictoryNodeId;
			PendingDefeatNodeId = Choice.DefeatNodeId;
			bCombatPending = true;
			Session->OnCombatStarted.Broadcast(Choice.CombatEncounterId);
			return;
		}
		// 普通无检定：线性进入结果节点（无检定语义下复用 SuccessNodeId 承载跳转）
		EnterNode(Choice.SuccessNodeId);
		return;
	}

	// 需要检定：立即掷骰并缓存快照，广播请求后等待 UI 动画回调 ResolveRoll
	const UILGameSettings* Settings = GetDefault<UILGameSettings>();
	PendingRoll.Skill = Choice.Skill;
	UILCheckSystem::RollCheck(
		Session->GetPlayerSkillValue(Choice.Skill),
		Choice.Difficulty,
		RollStream,
		PendingRoll,
		Settings ? Settings->bUseCriticalSuccess : true,
		Settings ? Settings->CriticalSuccessMax : 5,
		Settings ? Settings->CriticalFailureMin : 96);
	PendingSuccessNodeId = Choice.SuccessNodeId;
	PendingFailureNodeId = Choice.FailureNodeId;
	// 扣步时机移到检定结果确定后：这里只缓存，失败才真正扣
	bPendingConsumeStep = Choice.bConsumeStep;
	PendingStepCostType = Choice.StepCostType;
	bWaitingForRoll = true;
	Session->OnDiceRollRequested.Broadcast(PendingRoll);
}

void UILDialogueRunner::ResolveRoll()
{
	if (!bWaitingForRoll)
	{
		return;
	}
	bWaitingForRoll = false;
	ApplyRollOutcome(PendingRoll.Result);
	Session->OnDiceRollResolved.Broadcast();
}

void UILDialogueRunner::ApplyRollOutcome(EILRollResult Result)
{
	const bool bSuccess = (Result == EILRollResult::Success || Result == EILRollResult::CriticalSuccess);
	// 步数只在检定失败时扣：把「盘问花的时间」绑定到失败结果，成功不额外收费。
	// 不预判步数是否足够——检定已经掷出，失败方即便步数见底也要把这条分支走完。
	if (!bSuccess && bPendingConsumeStep && Session != nullptr)
	{
		Session->TryConsumeStep(PendingStepCostType, 1);
	}
	bPendingConsumeStep = false;
	// 大成功/大失败的特殊剧情分支待策划补表后接入，当前与普通成败走相同节点
	EnterNode(bSuccess ? PendingSuccessNodeId : PendingFailureNodeId);
}

void UILDialogueRunner::EnterNode(FName NodeId)
{
	CurrentNodeId = NodeId;
	if (Session == nullptr)
	{
		return;
	}

	const FILDialogueNode* Node = (DialogueTable != nullptr && !NodeId.IsNone())
		? DialogueTable->FindRow<FILDialogueNode>(NodeId, TEXT("EnterNode"), true)
		: nullptr;
	if (Node == nullptr)
	{
		// 空节点 = 对话结束或数据缺失：仅广播让 UI 收起对话，不视为错误
		Session->OnDialogueNodeChanged.Broadcast(NodeId);
		return;
	}

	// 先记账再应用副作用：任务系统按「节点是否到过」判定支线解锁/完成，必须早于任何副作用
	Session->MarkNodeVisited(NodeId);

	// 进入节点副作用按固定顺序应用：必得线索（关键线索保证主线推进）→ SAN → HP → 标记 → 技能点
	for (const FName ClueId : Node->GrantClues)
	{
		Session->GrantClue(ClueId);
	}
	if (Node->SanDelta != 0)
	{
		Session->ApplySANDelta(Node->SanDelta);
	}
	if (Node->HpDelta != 0)
	{
		Session->ApplyHPDelta(Node->HpDelta);
	}
	if (!Node->SetFlag.IsNone())
	{
		Session->SetFlag(Node->SetFlag);
	}

	// 队友入队：与 SetFlag 同属「进入即触发」的剧情副作用
	if (!Node->RecruitPartyMemberId.IsNone())
	{
		Session->AddPartyMember(Node->RecruitPartyMemberId);
	}
	if (Node->GrantSkillPoints != 0)
	{
		Session->AddSkillPoints(Node->GrantSkillPoints);
	}

	// 检查点节点：记录到 GameInstance，读档后可从此恢复对话
	if (Node->bIsCheckpoint)
	{
		if (UGameInstance* GameInst = Session->GetGameInstance())
		{
			if (UILGameInstance* ILGameInst = Cast<UILGameInstance>(GameInst))
			{
				ILGameInst->CurrentCheckpointNodeId = NodeId;
			}
		}
	}

	// 节点副作用扩展：世界表现类动作只请求不执行（Runner 不碰 Actor，执行方为 PC 订阅者）。
	// 语义与 GrantClues 一致=进入节点即触发；收尾节点意味着文案显示的同时开始转场/消失，
	// 对话 UI 的强制收起由 PC 处理器负责，保证状态一致。
	if (!Node->TeleportTargetTag.IsNone())
	{
		Session->RequestTeleportToTag(Node->TeleportTargetTag);
	}
	if (!Node->DespawnActorTag.IsNone())
	{
		Session->RequestDespawnByTag(Node->DespawnActorTag);
	}
	if (!Node->NextLevelName.IsNone())
	{
		Session->RequestLevelSwitch(Node->NextLevelName);
	}

	Session->OnDialogueNodeChanged.Broadcast(NodeId);
}

void UILDialogueRunner::ResolveCombat()
{
	if (!bCombatPending || Session == nullptr)
	{
		return;
	}
	bCombatPending = false;

	// 一次性回写战斗净伤害：主角归零由 ApplyHPDelta 内部自动触发昏迷隐藏记账；
	// 队友按 PendingAllyMemberIds 的顺序逐一对位回写（AllyNetHpDeltas[0] 恒为主角）
	if (PendingCombatResult.AllyNetHpDeltas.Num() > 0)
	{
		const int32 LeaderDelta = PendingCombatResult.AllyNetHpDeltas[0];
		if (LeaderDelta != 0)
		{
			Session->ApplyHPDelta(LeaderDelta);
		}
		for (int32 Index = 1; Index < PendingCombatResult.AllyNetHpDeltas.Num(); ++Index)
		{
			if (!PendingAllyMemberIds.IsValidIndex(Index - 1))
			{
				break;
			}
			Session->ApplyPartyHPDelta(PendingAllyMemberIds[Index - 1], PendingCombatResult.AllyNetHpDeltas[Index]);
		}
	}
	else if (PendingCombatResult.PlayerNetHpDelta != 0)
	{
		// 兼容：仅有单值净变化的历史数据仍按主角回写
		Session->ApplyHPDelta(PendingCombatResult.PlayerNetHpDelta);
	}
	const FName NextNode = PendingCombatResult.bPlayerVictory ? PendingVictoryNodeId : PendingDefeatNodeId;

	// 清空待决态，防止重复 Resolve（成对解锁铁律）
	PendingCombatResult = FILCombatResult();
	PendingVictoryNodeId = NAME_None;
	PendingDefeatNodeId = NAME_None;
	PendingAllyMemberIds.Reset();

	// 先广播收战斗面板（PC 隐藏 UI/切输入上下文），再进节点弹对话——顺序保证面板不叠
	Session->OnCombatFinished.Broadcast();
	EnterNode(NextNode);
}

void UILDialogueRunner::ResolveCombatWith(const FILCombatResult& InResult)
{
	if (!bCombatPending || Session == nullptr)
	{
		return;
	}
	bCombatPending = false;

	// 一次性回写战斗净伤害：主角归零由 ApplyHPDelta 内部自动触发昏迷隐藏记账；
	// 队友按 PendingAllyMemberIds 的顺序逐一对位回写（AllyNetHpDeltas[0] 恒为主角）
	if (InResult.AllyNetHpDeltas.Num() > 0)
	{
		const int32 LeaderDelta = InResult.AllyNetHpDeltas[0];
		if (LeaderDelta != 0)
		{
			Session->ApplyHPDelta(LeaderDelta);
		}
		for (int32 Index = 1; Index < InResult.AllyNetHpDeltas.Num(); ++Index)
		{
			if (!PendingAllyMemberIds.IsValidIndex(Index - 1))
			{
				break;
			}
			Session->ApplyPartyHPDelta(PendingAllyMemberIds[Index - 1], InResult.AllyNetHpDeltas[Index]);
		}
	}
	else if (InResult.PlayerNetHpDelta != 0)
	{
		// 兼容：仅有单值净变化的历史数据仍按主角回写
		Session->ApplyHPDelta(InResult.PlayerNetHpDelta);
	}

	// 撤退成功不等于被打倒：优先走胜利后的汇合节点，未配置时才退回失败节点
	FName NextNode = NAME_None;
	if (InResult.bPlayerEscaped)
	{
		NextNode = !PendingVictoryNodeId.IsNone() ? PendingVictoryNodeId : PendingDefeatNodeId;
	}
	else
	{
		NextNode = InResult.bPlayerVictory ? PendingVictoryNodeId : PendingDefeatNodeId;
	}

	// 清空待决态，防止重复 Resolve（成对解锁铁律）
	PendingCombatResult = FILCombatResult();
	PendingVictoryNodeId = NAME_None;
	PendingDefeatNodeId = NAME_None;
	PendingAllyMemberIds.Reset();
	PendingCombatAllies.Reset();
	PendingCombatEnemies.Reset();

	// 先广播收战斗 HUD（PC 切输入上下文），再进节点弹对话——顺序保证界面不叠
	Session->OnCombatFinished.Broadcast();
	EnterNode(NextNode);
}
