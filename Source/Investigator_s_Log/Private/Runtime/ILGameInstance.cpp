#include "Runtime/ILGameInstance.h"

#include "Data/ILGameSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Runtime/ILGameModeBase.h"
#include "Save/ILSaveGame.h"
#include "Subsystems/ILBgmSubsystem.h"
#include "Subsystems/ILDialogueRunner.h"
#include "Subsystems/ILGameSessionSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogInvestigatorGame, Log, All);

void UILGameInstance::Init()
{
	Super::Init();
}

void UILGameInstance::OnStart()
{
	Super::OnStart();

	// 首个世界已创建，此时才有有效的 World 供 2D 音频组件使用；
	// 该回调整个 GameInstance 生命周期只触发一次，因此切关卡不会让音乐重头播
	if (UILBgmSubsystem* BgmSubsystem = GetSubsystem<UILBgmSubsystem>())
	{
		BgmSubsystem->PlayDefaultBGM();
	}
}

void UILGameInstance::ResetRun()
{
	// 清空周目数据并按属性回满；技能池/标记位/时间线随新模型一并归零
	PlayerModel = FILPlayerModel();
	PlayerModel.InitializeFromAttributes();
	if (const UILGameSettings* Settings = GetDefault<UILGameSettings>())
	{
		PlayerModel.SkillPoints = Settings->InitialSkillPoints;
	}
	CurrentCheckpointNodeId = NAME_None;
	DespawnedActorTags.Reset();
}

UILGameSessionSubsystem* UILGameInstance::GetSession() const
{
	// GameInstance 的同名子系统在 Init 阶段已创建，正常恒非空
	return GetSubsystem<UILGameSessionSubsystem>();
}

void UILGameInstance::LoadScene(FName SceneId)
{
	// 先记录目标场景，保证状态一致；关卡软引用跳转在步骤 6 接场景表后完善
	PlayerModel.CurrentSceneId = SceneId;
	UE_LOG(LogInvestigatorGame, Log, TEXT("[IL] LoadScene: %s"), *SceneId.ToString());
}

bool UILGameInstance::HasSaveRun() const
{
	return UGameplayStatics::DoesSaveGameExist(TEXT("ILSaveSlot"), 0);
}

bool UILGameInstance::SaveRun()
{
	UILSaveGame* SaveObj = Cast<UILSaveGame>(UGameplayStatics::CreateSaveGameObject(UILSaveGame::StaticClass()));
	if (SaveObj == nullptr)
	{
		return false;
	}

	// 模型与检查点直接快照；检定种子与一次性选项存在本关运行器里，经 GameMode 取出
	SaveObj->SaveVersion = UILSaveGame::CurrentSaveVersion;
	SaveObj->PlayerModel = PlayerModel;
	SaveObj->CurrentCheckpointNodeId = CurrentCheckpointNodeId;
	// 关卡名与消失集合：跨关卡读档与剧情销毁复现的依据
	SaveObj->CurrentLevelName = UGameplayStatics::GetCurrentLevelName(this);
	SaveObj->DespawnedActorTags = DespawnedActorTags.Array();
	if (const UWorld* World = GetWorld())
	{
		if (const AILGameModeBase* GameMode = Cast<AILGameModeBase>(World->GetAuthGameMode()))
		{
			if (const UILDialogueRunner* Runner = GameMode->GetDialogueRunner())
			{
				SaveObj->RandomSeed = Runner->GetRollSeed();
				SaveObj->UsedChoiceIds = Runner->GetUsedChoiceIds();
			}
		}
	}

	return UGameplayStatics::SaveGameToSlot(SaveObj, TEXT("ILSaveSlot"), 0);
}

bool UILGameInstance::LoadRun()
{
	UILSaveGame* SaveObj = Cast<UILSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("ILSaveSlot"), 0));
	if (SaveObj == nullptr || SaveObj->SaveVersion != UILSaveGame::CurrentSaveVersion)
	{
		// 无档或版本不符：直接判失败，由调用方决定回落新周目
		return false;
	}

	PlayerModel = SaveObj->PlayerModel;
	CurrentCheckpointNodeId = SaveObj->CurrentCheckpointNodeId;

	// 运行器状态先暂存：Runner 每关新建，由 GameMode 装配时注入
	PendingUsedChoiceIds = SaveObj->UsedChoiceIds;
	PendingRollSeed = SaveObj->RandomSeed;
	bHasPendingRunnerState = true;

	// 消失集合恢复：跨关卡复现剧情销毁的依据（旧档无此字段时为空数组，安全降级）
	DespawnedActorTags = TSet<FName>(SaveObj->DespawnedActorTags);

	// 跨关卡读档：先切到存档时的关卡；检查点对话由新关卡 GameMode 装配后自动恢复
	const FString CurrentLevel = UGameplayStatics::GetCurrentLevelName(this);
	if (!SaveObj->CurrentLevelName.IsEmpty() && SaveObj->CurrentLevelName != CurrentLevel)
	{
		bPendingCheckpointResume = true;
		UGameplayStatics::OpenLevel(this, FName(*SaveObj->CurrentLevelName));
		// HUD 刷新交给新关卡的装配流程与委托链，此处直接返回
		return true;
	}

	// 恢复后立即走既有委托链刷新 HUD（HP/SAN/步数）
	if (UILGameSessionSubsystem* Session = GetSession())
	{
		Session->BroadcastStats();
	}
	return true;
}

void UILGameInstance::AddDespawnedActorTagForLevel(FName LevelName, FName Tag)
{
	// 前缀把消失记录绑定到关卡：同一 Tag 在不同关卡互不影响，
	// 避免「1-1 让玛格丽特消失」导致后续关卡里的同名 NPC 一起被销毁
	if (LevelName.IsNone() || Tag.IsNone())
	{
		return;
	}
	DespawnedActorTags.Add(FName(*(LevelName.ToString() + TEXT("::") + Tag.ToString())));
}

void UILGameInstance::GetDespawnedActorTagsForLevel(FName LevelName, TSet<FName>& OutTags) const
{
	OutTags.Reset();
	if (LevelName.IsNone())
	{
		return;
	}

	const FString Prefix = LevelName.ToString() + TEXT("::");
	for (const FName& Scoped : DespawnedActorTags)
	{
		const FString ScopedStr = Scoped.ToString();
		// 只认带本关前缀的记录；旧存档里的无前缀条目会被自然忽略（等于该 NPC 未消失）
		if (ScopedStr.StartsWith(Prefix, ESearchCase::CaseSensitive))
		{
			OutTags.Add(FName(*ScopedStr.RightChop(Prefix.Len())));
		}
	}
}
