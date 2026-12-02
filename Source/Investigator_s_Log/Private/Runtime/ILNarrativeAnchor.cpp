#include "Runtime/ILNarrativeAnchor.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Runtime/ILGameModeBase.h"
#include "Runtime/ILPlayerController.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AILNarrativeAnchor::AILNarrativeAnchor()
{
	PrimaryActorTick.bCanEverTick = false;

	// 根组件用带尺寸的碰撞盒：交互射线只需 ECC_Visibility 命中即可，不依赖外观模型是否有碰撞。
	// 显式设 BlockAllDynamic——StaticMesh/SkeletalMesh 的默认 NoCollision 是「悬停无提示、按 E 无反应」的常见根因。
	CollisionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("CollisionBox"));
	CollisionBox->SetBoxExtent(FVector(60.f, 60.f, 120.f));
	CollisionBox->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = CollisionBox;

	// 外观模型挂碰撞盒下且不参与碰撞，避免与根碰撞盒叠加出两次命中
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComponent"));
	MeshComponent->SetupAttachment(RootComponent);
	MeshComponent->SetCollisionProfileName(TEXT("NoCollision"));

	// 默认给一个引擎基础方块作外观：拖进关卡立刻能看见并定位，避免「放了但找不到」；
	// 缩放压成薄门板形状贴近门口交互物观感，需要时可在关卡里替换为正式模型
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (DefaultMesh.Succeeded())
	{
		MeshComponent->SetStaticMesh(DefaultMesh.Object);
		MeshComponent->SetRelativeScale3D(FVector(0.9f, 0.12f, 1.2f));
	}
}

void AILNarrativeAnchor::BeginPlay()
{
	Super::BeginPlay();

	if (BeginPlayNarrationSceneId.IsNone() || GetWorld() == nullptr)
	{
		return;
	}

	if (BeginPlayNarrationDelay <= 0.f)
	{
		PlayBeginPlayNarration();
		return;
	}

	// 延迟到开场淡入与旁白默认启动延迟之后，避免字幕压在黑屏里看不见
	GetWorld()->GetTimerManager().SetTimer(
		NarrationTimerHandle, this, &AILNarrativeAnchor::PlayBeginPlayNarration, BeginPlayNarrationDelay, false);
}

void AILNarrativeAnchor::PlayBeginPlayNarration()
{
	UWorld* World = GetWorld();
	AILGameModeBase* GameMode = World != nullptr ? Cast<AILGameModeBase>(World->GetAuthGameMode()) : nullptr;
	if (GameMode != nullptr)
	{
		GameMode->RequestSceneNarrations(BeginPlayNarrationSceneId);
	}
}

FText AILNarrativeAnchor::GetInteractPrompt_Implementation() const
{
	// 未配置对话节点时返回空文本：HUD 据此不显示提示，避免「有提示但按 E 没反应」
	if (DialogueNodeId.IsNone())
	{
		return FText::GetEmpty();
	}

	// 兜底：细节面板漏填提示文案时给通用文案，避免出现「悬停无提示、以为交互坏了」的假象
	return InteractPrompt.IsEmpty() ? FText::FromString(TEXT("[E] 交互")) : InteractPrompt;
}

void AILNarrativeAnchor::OnInteract_Implementation(AILPlayerController* InController)
{
	// 参数未使用：交互发起方信息由接口约定保留，本实现只按配置的节点启动对话
	(void)InController;

	if (DialogueNodeId.IsNone())
	{
		return;
	}

	UWorld* World = GetWorld();
	AILGameModeBase* GameMode = World != nullptr ? Cast<AILGameModeBase>(World->GetAuthGameMode()) : nullptr;
	if (GameMode != nullptr)
	{
		GameMode->StartDialogue(DialogueNodeId);
	}
}