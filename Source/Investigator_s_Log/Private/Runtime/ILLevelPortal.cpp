#include "Runtime/ILLevelPortal.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Runtime/ILGameInstance.h"
#include "Subsystems/ILGameSessionSubsystem.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AILLevelPortal::AILLevelPortal()
{
	PrimaryActorTick.bCanEverTick = false;

	// 触发盒作根组件：只响应 Pawn 通道的 Overlap。
	// 不用 SetCollisionProfileName("Trigger") 是刻意的——项目里 Pawn 侧碰撞预设各不相同，
	// 显式设 response 才能保证无论对方用什么预设都能产生 Overlap 事件。
	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetBoxExtent(FVector(120.f, 120.f, 150.f));
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TriggerBox->SetGenerateOverlapEvents(true);
	RootComponent = TriggerBox;

	// 外观模型不参与碰撞，仅用于在关卡里看得见、方便摆放
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComponent"));
	MeshComponent->SetupAttachment(RootComponent);
	MeshComponent->SetCollisionProfileName(TEXT("NoCollision"));

	// 默认用引擎圆柱体压成一片竖直薄圆盘，贴近传送门观感；需要时可在关卡里替换模型
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (DefaultMesh.Succeeded())
	{
		MeshComponent->SetStaticMesh(DefaultMesh.Object);
		MeshComponent->SetRelativeScale3D(FVector(2.4f, 2.4f, 0.08f));
		MeshComponent->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
	}
}

void AILLevelPortal::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &AILLevelPortal::HandleBeginOverlap);

	if (ActivationDelay <= 0.f)
	{
		bPortalArmed = true;
		return;
	}

	// 延迟激活：切关后新关卡的出生点可能与出口门重叠，不延迟会被立刻传回去形成死循环
	GetWorldTimerManager().SetTimer(
		ActivationTimerHandle, this, &AILLevelPortal::EnablePortal, ActivationDelay, false);
}

void AILLevelPortal::EnablePortal()
{
	bPortalArmed = true;
}

void AILLevelPortal::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	// 未过激活延迟、或已触发过（且禁止重入）时一律忽略
	if (!bPortalArmed || (bBlockReentry && bTriggered))
	{
		return;
	}

	// 只认玩家 Pawn：避免场景物件、子弹、道具误触
	const APawn* OverlappingPawn = Cast<APawn>(OtherActor);
	if (OverlappingPawn == nullptr)
	{
		return;
	}

	if (TargetLevelName.IsNone())
	{
		return;
	}

	if (bBlockReentry)
	{
		bTriggered = true;
	}

	// 切关走会话广播而不是直接 OpenLevel：黑屏淡入淡出与对话收尾统一由 PlayerController 负责。
	// 注意不要在切关前请求旁白——那会在旧关卡播新关卡的旁白，属于串场。
	UILGameSessionSubsystem* Session = nullptr;
	if (UILGameInstance* ILGameInst = Cast<UILGameInstance>(GetGameInstance()))
	{
		Session = ILGameInst->GetSession();
	}
	if (Session != nullptr)
	{
		Session->RequestLevelSwitch(TargetLevelName);
	}
}