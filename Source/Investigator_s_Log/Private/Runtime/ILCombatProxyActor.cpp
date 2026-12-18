#include "Runtime/ILCombatProxyActor.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AILCombatProxyActor::AILCombatProxyActor()
{
	PrimaryActorTick.bCanEverTick = false;

	MeshComp = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("MeshComp"));
	// 战斗替身不参与交互射线，也不启用物理：一旦开物理就会在 PIE 开始瞬间掉出世界
	MeshComp->SetCollisionProfileName(TEXT("NoCollision"));
	MeshComp->SetSimulatePhysics(false);
	MeshComp->SetGenerateOverlapEvents(false);
	RootComponent = MeshComp;

	// 兜底占位：替身没有任何骨骼网格资产，若不加可见形状，匹配失败时敌人会在战斗中完全隐身
	PlaceholderMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderMesh"));
	PlaceholderMesh->SetupAttachment(MeshComp);
	PlaceholderMesh->SetCollisionProfileName(TEXT("NoCollision"));
	PlaceholderMesh->SetGenerateOverlapEvents(false);
	PlaceholderMesh->SetCastShadow(false);

	// 引擎自带的基础圆柱（默认高 100、半径 50），缩放到接近人形比例
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh.Succeeded())
	{
		PlaceholderMesh->SetStaticMesh(CylinderMesh.Object);
		PlaceholderMesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.8f));
		PlaceholderMesh->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
	}
}

void AILCombatProxyActor::SetupFromUnit(const FILCombatantDef& InDef)
{
	UnitId = InDef.UnitId;

	// 替身没有任何外观资产（只有占位形状）：若战斗中「看不到敌人」，
	// 先看这条日志确认是不是走了替身，而不是去查站位或相机
	UE_LOG(LogTemp, Warning, TEXT("[IL战斗] 单位 %s 使用了无骨骼网格的临时替身（仅占位形状可见）"),
		*InDef.UnitId.ToString());
}

bool AILCombatProxyActor::PlayCombatMontage(UAnimMontage* InMontage)
{
	if (InMontage == nullptr || MeshComp == nullptr)
	{
		return false;
	}

	UAnimInstance* AnimInstance = MeshComp->GetAnimInstance();
	if (AnimInstance == nullptr)
	{
		// 替身没有指定 Anim Class 属正常情况：调用方应走位移/抖动降级演出
		return false;
	}

	return AnimInstance->Montage_Play(InMontage, 1.f) > 0.f;
}

void AILCombatProxyActor::PlayHitReact(float InStrength)
{
	if (InStrength <= 0.f)
	{
		return;
	}

	// 无动画资产时的受击反馈：短促缩放脉冲，配合震屏足以让玩家看出「打到了」
	const FVector BaseScale = GetActorScale3D();
	const float ClampedStrength = FMath::Clamp(InStrength, 0.f, 1.f);
	SetActorScale3D(BaseScale * (1.f + 0.08f * ClampedStrength));

	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	FTimerHandle RestoreHandle;
	FTimerDelegate RestoreDelegate = FTimerDelegate::CreateWeakLambda(this, [this, BaseScale]()
	{
		SetActorScale3D(BaseScale);
	});
	World->GetTimerManager().SetTimer(RestoreHandle, RestoreDelegate, 0.12f, false);
}
