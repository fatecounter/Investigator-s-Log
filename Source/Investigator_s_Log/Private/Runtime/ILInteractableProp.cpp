#include "Runtime/ILInteractableProp.h"

#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Runtime/ILGameModeBase.h"
#include "Runtime/ILPlayerController.h"

AILInteractableProp::AILInteractableProp()
{
	PrimaryActorTick.bCanEverTick = false;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComponent"));
	SetRootComponent(MeshComponent);

	// 在 C++ 层一次性设死碰撞：StaticMesh 资产默认可能是 NoCollision，
	// 会让交互射线（ECC_Visibility）直接穿透，表现为「悬停无提示、按 E 无反应」。
	MeshComponent->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	MeshComponent->SetGenerateOverlapEvents(false);
}

FText AILInteractableProp::GetInteractPrompt_Implementation() const
{
	return InteractPrompt;
}

void AILInteractableProp::OnInteract_Implementation(AILPlayerController* Controller)
{
	if (bConsumeOnInteract && bHasBeenInteracted)
	{
		return;
	}

	if (StartNodeId.IsNone())
	{
		// 属于关卡配置遗漏，只在开发期提示，不打断玩家流程。
		UE_LOG(LogTemp, Warning, TEXT("[ILInteractableProp] %s 的 StartNodeId 未配置，交互被忽略。"), *GetName());
		return;
	}

	AILGameModeBase* GameMode = Cast<AILGameModeBase>(UGameplayStatics::GetGameMode(this));
	if (GameMode == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ILInteractableProp] 未取到 AILGameModeBase，无法启动对话。"));
		return;
	}

	// 统一走 GameMode 的入口，让 DialogueRedirects 等既有前置逻辑继续生效，
	// 而不是绕过它直接操作对话运行器。
	GameMode->StartDialogue(StartNodeId);

	bHasBeenInteracted = true;
}