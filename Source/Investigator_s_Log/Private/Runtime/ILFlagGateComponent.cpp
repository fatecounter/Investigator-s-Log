#include "Runtime/ILFlagGateComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Runtime/ILCombatCameraShake.h"
#include "Runtime/ILGameInstance.h"
#include "Subsystems/ILGameSessionSubsystem.h"

UILFlagGateComponent::UILFlagGateComponent()
{
	// 组件只响应事件（对话推进），不需要每帧 Tick
	PrimaryComponentTick.bCanEverTick = false;
}

void UILFlagGateComponent::BeginPlay()
{
	Super::BeginPlay();

	// 未配置标记时完全不介入：避免误挂组件就把角色弄成隐形
	if (RequiredFlag.IsNone())
	{
		return;
	}

	const UWorld* World = GetWorld();
	UILGameInstance* ILGameInst = World ? Cast<UILGameInstance>(World->GetGameInstance()) : nullptr;
	UILGameSessionSubsystem* Session = ILGameInst ? ILGameInst->GetSession() : nullptr;
	if (Session == nullptr)
	{
		return;
	}

	// 先按当前标记状态落一次，覆盖「读档 / 重新进关」的情况：
	// 标记存在玩家模型中会跨关卡保留，此时角色应当直接呈现正确状态
	const bool bFlagSatisfied = Session->HasFlag(RequiredFlag);
	ApplyState(bFlagSatisfied);

	// 标记是单向的（写入后不会被清除），因此只有当前尚未满足时才需要等待后续对话推进
	if (!bFlagSatisfied)
	{
		Session->OnDialogueNodeChanged.AddDynamic(this, &UILFlagGateComponent::HandleDialogueNodeChanged);
		bBoundToSession = true;
	}
}

void UILFlagGateComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 解绑必须在销毁前完成，否则会话层持有悬空回调
	if (bBoundToSession)
	{
		if (const UWorld* World = GetWorld())
		{
			if (UILGameInstance* ILGameInst = Cast<UILGameInstance>(World->GetGameInstance()))
			{
				if (UILGameSessionSubsystem* Session = ILGameInst->GetSession())
				{
					Session->OnDialogueNodeChanged.RemoveDynamic(this, &UILFlagGateComponent::HandleDialogueNodeChanged);
				}
			}
		}
		bBoundToSession = false;
	}

	Super::EndPlay(EndPlayReason);
}

void UILFlagGateComponent::HandleDialogueNodeChanged(FName NodeId)
{
	// 本实现不区分具体节点：任何对话推进后都重新查一次标记，
	// 命中即落地并退订，之后不再产生回调开销
	(void)NodeId;

	if (RequiredFlag.IsNone())
	{
		return;
	}

	const UWorld* World = GetWorld();
	UILGameInstance* ILGameInst = World ? Cast<UILGameInstance>(World->GetGameInstance()) : nullptr;
	UILGameSessionSubsystem* Session = ILGameInst ? ILGameInst->GetSession() : nullptr;
	if (Session == nullptr || !Session->HasFlag(RequiredFlag))
	{
		return;
	}

	ApplyState(true);

	// 一次性目标已达成，退订避免后续每次对话推进都做无用的查询
	if (bBoundToSession)
	{
		Session->OnDialogueNodeChanged.RemoveDynamic(this, &UILFlagGateComponent::HandleDialogueNodeChanged);
		bBoundToSession = false;
	}
}

void UILFlagGateComponent::ApplyState(bool bFlagSatisfied)
{
	AActor* Owner = GetOwner();
	if (Owner == nullptr)
	{
		return;
	}

	// bHideUntilFlagSet=true  → 标记满足才显示（满足时隐藏=false）
	// bHideUntilFlagSet=false → 标记满足才隐藏（满足时隐藏=true）
	const bool bShouldHide = bHideUntilFlagSet ? !bFlagSatisfied : bFlagSatisfied;

	// 「登场」只在真正的状态跳变时成立：首次应用（BeginPlay 决定初始可见性）
	// 与重复应用同一状态都不算，否则每次进关都会无缘无故震一下。
	const bool bRevealedNow = bHasAppliedState && bLastAppliedHidden && !bShouldHide;
	bHasAppliedState = true;
	bLastAppliedHidden = bShouldHide;

	Owner->SetActorHiddenInGame(bShouldHide);

	// 隐藏必须同时关碰撞：SetActorHiddenInGame 只影响渲染，
	// 不关碰撞的话玩家看不见角色却仍能触发交互
	if (bDisableCollisionWhenHidden)
	{
		Owner->SetActorEnableCollision(!bShouldHide);
	}

	// 显形瞬间震屏一次，让「突然登场」有体感冲击；首次应用与重复应用都不触发
	if (bRevealedNow && bShakeOnReveal)
	{
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		{
			UILCombatCameraShake::Play(PC, RevealShakeStrength, RevealShakeDuration);
		}
	}
}