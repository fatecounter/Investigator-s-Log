#include "Subsystems/ILGameSessionSubsystem.h"

#include "Data/ILGameSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Runtime/ILGameInstance.h"

void UILGameSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// 缓存全局设置（Config 类单例，读取零开销）并随机化掷骰种子
	CachedSettings = GetMutableDefault<UILGameSettings>();
	RollStream = FRandomStream(FMath::Rand());
}

const FILPlayerModel& UILGameSessionSubsystem::GetModel() const
{
	// 正式运行流程 GameInstance 恒为 UILGameInstance；
	// 类型异常（如默认 GameInstance 的编辑器场景）时回退静态空模型，避免解引用崩溃
	const UILGameInstance* ILGameInst = Cast<UILGameInstance>(GetGameInstance());
	static const FILPlayerModel EmptyModel;
	return ILGameInst ? ILGameInst->GetModel() : EmptyModel;
}

int32 UILGameSessionSubsystem::GetPlayerSkillValue(EILSkill Skill) const
{
	return GetModel().Skills.GetSkill(Skill);
}

FRandomStream& UILGameSessionSubsystem::GetRollStream()
{
	return RollStream;
}

FILPlayerModel& UILGameSessionSubsystem::GetModelMutable()
{
	// 与 GetModel 同源；Cast 失败时使用静态可写占位（仅在异常流程出现）
	UILGameInstance* ILGameInst = Cast<UILGameInstance>(GetGameInstance());
	static FILPlayerModel FallbackModel;
	return ILGameInst ? ILGameInst->GetModelMutable() : FallbackModel;
}

void UILGameSessionSubsystem::ApplyHPDelta(int32 Delta)
{
	FILPlayerModel& Model = GetModelMutable();
	const int32 OldHP = Model.CurrentHP;
	Model.ApplyHP(Delta);
	// 隐藏机制：HP 归零瞬间才记一次昏迷账（苏醒时间拖延 + 终章难度 +1），全程无 UI 提示
	if (Model.CurrentHP <= 0 && OldHP > 0)
	{
		const int32 WastedHours = CachedSettings ? CachedSettings->WastedHoursPerFaint : 2;
		Model.Time.ApplyFaint(WastedHours);
		// 昏迷醒来只恢复少量 HP（带伤苏醒）：若血量停在 0，下一场战斗会以 0 血入场被立刻判负，
		// 且「归零瞬间」守卫 OldHP > 0 永远不会再成立，昏迷次数将永远只能记到一次
		Model.ApplyHP(FMath::Max(1, Model.Attributes.GetMaxHP() / 4));
	}
	BroadcastStats();
}

void UILGameSessionSubsystem::ApplyPartyHPDelta(FName MemberId, int32 Delta)
{
	FILPlayerModel& Model = GetModelMutable();
	if (FILPartyMemberState* Member = Model.FindPartyMember(MemberId))
	{
		// 队友 HP 归零不触发昏迷记账，是否离队由剧情标记（bIsGone）决定
		Member->ApplyHP(Delta);
	}
	BroadcastStats();
}

bool UILGameSessionSubsystem::AddPartyMember(FName MemberId)
{
	FILPlayerModel& Model = GetModelMutable();

	// 幂等：已在队伍中直接返回，不重置队友当前 HP/SAN
	if (Model.FindPartyMember(MemberId) != nullptr)
	{
		return false;
	}

	// 依据策划案角色定位推导的初始配置（策划案只给技能倾向，战斗数值按 COC 口径折算，可按需调整）
	FILPartyMemberState Member;
	Member.MemberId = MemberId;
	if (MemberId == FName(TEXT("Margaret")))
	{
		// 战地退伍老兵：格斗最强、体格结实；一战目睹深潜者，SAN 上限偏低（易崩溃）
		Member.DisplayName = NSLOCTEXT("IL", "PartyMargaret", "玛格丽特·黑尔");
		Member.DEX = 55;
		Member.CombatSkill = 60;
		Member.MaxHP = 13;
		Member.DamageMin = 1;
		Member.DamageMax = 4;
		Member.MaxSAN = 25;
	}
	else if (MemberId == FName(TEXT("Elias")))
	{
		// 神秘学教授：战斗能力弱；知道太多导致 SAN 已有损
		Member.DisplayName = NSLOCTEXT("IL", "PartyElias", "伊莱亚斯·沃德");
		Member.DEX = 45;
		Member.CombatSkill = 25;
		Member.MaxHP = 10;
		Member.DamageMin = 1;
		Member.DamageMax = 3;
		Member.MaxSAN = 35;
	}
	else if (MemberId == FName(TEXT("Ruth")))
	{
		// 小报记者：身手灵活但战斗一般
		Member.DisplayName = NSLOCTEXT("IL", "PartyRuth", "露丝·阿彻");
		Member.DEX = 60;
		Member.CombatSkill = 35;
		Member.MaxHP = 11;
		Member.DamageMin = 1;
		Member.DamageMax = 4;
		Member.MaxSAN = 30;
	}
	else
	{
		// 未知 ID 不允许静默创建空队友，避免数据表配错时出现无名单位
		UE_LOG(LogTemp, Warning, TEXT("[IL队伍] 未知队友 ID: %s，忽略入队"), *MemberId.ToString());
		return false;
	}

	// COC 规则：闪避 = DEX×3，上限 90（三人 DEX×3 均触顶）
	Member.Evade = FMath::Min(Member.DEX * 3, 90);
	// 满血满 SAN 入场；bIsBroken/bIsBetrayed/bSecretRevealed/bIsGone 保持默认 false
	Member.CurrentHP = Member.MaxHP;
	Member.CurrentSAN = Member.MaxSAN;

	Model.Party.Add(MoveTemp(Member));
	BroadcastStats();
	return true;
}

void UILGameSessionSubsystem::ApplySANDelta(int32 Delta)
{
	// SAN 归零做数值钳制，并由 ApplySAN 置 Model.bIsBroken；癫狂演出与坏结局分支由剧情层消费该标记
	GetModelMutable().ApplySAN(Delta);
	BroadcastStats();
}

void UILGameSessionSubsystem::GrantClue(FName ClueId)
{
	FILPlayerModel& Model = GetModelMutable();
	Model.Investigation.AddClue(ClueId);
	// 附带信息完整度，UI 可直接显示「线索收集 3/10」
	OnClueCollected.Broadcast(ClueId, Model.Investigation.GetCompletionRate(CurrentTotalClueCount));
}

bool UILGameSessionSubsystem::TryConsumeStep(EILActionType ActionType, int32 Cost)
{
	// ActionType 当前仅用于日志归类；限步段不足时返回 false 由调用方阻止交互
	const bool bSpent = GetModelMutable().Time.TrySpendStep(Cost);
	if (bSpent)
	{
		BroadcastStats();
	}
	return bSpent;
}

void UILGameSessionSubsystem::BeginScene(const FILSceneRow& SceneRow, FName SceneId)
{
	FILPlayerModel& Model = GetModelMutable();
	CurrentTotalClueCount = SceneRow.TotalClueCount;

	// 步数池：场景表覆盖值优先，否则按属性公式 + 全局参数计算；自由段传 0
	int32 Budget = SceneRow.StepBudgetOverride;
	if (Budget <= 0)
	{
		Budget = Model.Attributes.GetStepBudget(
			CachedSettings ? CachedSettings->StepBudgetBase : 15,
			CachedSettings ? CachedSettings->StepBudgetIntDivisor : 1.5f,
			CachedSettings ? CachedSettings->StepBudgetMin : 8,
			CachedSettings ? CachedSettings->StepBudgetMax : 25);
	}
	Model.Time.BeginScene(SceneRow.bLimitedSteps ? Budget : 0);
	Model.CurrentSceneId = SceneId;
	BroadcastStats();
}

void UILGameSessionSubsystem::SetFlag(FName Flag)
{
	GetModelMutable().Flags.Add(Flag);
}

bool UILGameSessionSubsystem::HasFlag(FName Flag) const
{
	return GetModel().Flags.Contains(Flag);
}

void UILGameSessionSubsystem::MarkNodeVisited(FName InNodeId)
{
	if (InNodeId.IsNone())
	{
		return;
	}
	// 仅首次到达才写入顺序数组：主线进度按「首次到达」语义计算，重复访问不得打乱顺序
	// 注意 TSet::Add 返回 FSetElementId 而非 bool，必须先用 Contains 判断
	if (!VisitedNodeIds.Contains(InNodeId))
	{
		VisitedNodeIds.Add(InNodeId);
		VisitedNodeOrder.Add(InNodeId);
	}
}

bool UILGameSessionSubsystem::WasNodeVisited(FName InNodeId) const
{
	return VisitedNodeIds.Contains(InNodeId);
}

FName UILGameSessionSubsystem::GetLastVisitedNodeId() const
{
	return (VisitedNodeOrder.Num() > 0) ? VisitedNodeOrder.Last() : NAME_None;
}

void UILGameSessionSubsystem::AddSkillPoints(int32 Points)
{
	GetModelMutable().SkillPoints += Points;
}

void UILGameSessionSubsystem::FinishRun(FName EndingId)
{
	// 结算界面（唯一允许点破昏迷隐藏机制的界面）将读取 Time.FaintCount / WastedHours
	OnRunFinished.Broadcast(EndingId);
}

void UILGameSessionSubsystem::RequestTeleportToTag(FName TargetTag)
{
	if (!TargetTag.IsNone())
	{
		OnTeleportRequested.Broadcast(TargetTag);
	}
}

void UILGameSessionSubsystem::RequestDespawnByTag(FName ActorTag)
{
	if (ActorTag.IsNone())
	{
		return;
	}
	// 记账先于广播：保证蓝图直调入口时存档集合也不漏（跨关卡读档复现销毁的依据）
	// 记账时带关卡前缀，使消失记录只作用于当前关卡，避免误杀其它关卡的同名 NPC
	if (UILGameInstance* ILGameInst = Cast<UILGameInstance>(GetGameInstance()))
	{
		if (const UWorld* World = GetWorld())
		{
			const FString LevelName = UGameplayStatics::GetCurrentLevelName(World, /*bRemovePrefixString=*/true);
			ILGameInst->AddDespawnedActorTagForLevel(FName(*LevelName), ActorTag);
		}
	}
	OnDespawnRequested.Broadcast(ActorTag);
}

void UILGameSessionSubsystem::RequestLevelSwitch(FName LevelName)
{
	if (!LevelName.IsNone())
	{
		OnLevelSwitchRequested.Broadcast(LevelName);
	}
}

void UILGameSessionSubsystem::BroadcastStats()
{
	const FILPlayerModel& Model = GetModel();
	OnStatChanged.Broadcast(Model.CurrentHP, Model.CurrentSAN, Model.Time.GetRemainingSteps());
}
