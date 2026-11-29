#include "Runtime/ILTopDownPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** 贴地吸附探测距离（cm）：覆盖一般下坡步伐，防止坡面行走时频繁误判悬空。 */
	constexpr float GroundSnapDistance = 12.f;
}

AILTopDownPawn::AILTopDownPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	// 碰撞盒根：给 FloatingPawnMovement 的扫掠检测提供形状（此前 USceneComponent 无碰撞，
	// 玩家穿透 Blocking Volume 与一切墙体）；「Pawn」预设对世界静态物为阻挡
	RootComponent = CreateDefaultSubobject<UBoxComponent>(TEXT("Root"));
	Cast<UBoxComponent>(RootComponent)->SetBoxExtent(FVector(50.f, 50.f, 100.f));
	Cast<UBoxComponent>(RootComponent)->SetCollisionProfileName(TEXT("Pawn"));

	// 俯视相机直接挂根组件：抬高 900 并俯角 -60°，实现类博德之门俯视角
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetRelativeLocation(FVector(0.f, 0.f, 900.f));
	Camera->SetRelativeRotation(FRotator(-60.f, 0.f, 0.f));

	MovementComponent = CreateDefaultSubobject<UFloatingPawnMovement>(TEXT("Movement"));
}

void AILTopDownPawn::BeginPlay()
{
	Super::BeginPlay();
}

void AILTopDownPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 两态垂直物理：空中=解析抛物线（v0 参数化：跳跃=JumpVelocity；走出边缘=0 自由落体）
	if (bIsAirborne)
	{
		const float PrevTime = AirborneTime;
		AirborneTime += DeltaSeconds;
		const float Gravity = 980.f * GravityScale;
		const float ZPrev = AirborneVerticalVelocity * PrevTime - 0.5f * Gravity * PrevTime * PrevTime;
		const float ZNow = AirborneVerticalVelocity * AirborneTime - 0.5f * Gravity * AirborneTime * AirborneTime;
		const float DeltaZ = ZNow - ZPrev;

		FHitResult Hit;
		AddActorWorldOffset(FVector(0.f, 0.f, DeltaZ), true, &Hit);
		if (Hit.bBlockingHit && DeltaZ < 0.f)
		{
			// 向下被阻挡 = 落地 → 回贴地态（吸附下一帧接管，基准与起跳一致保证升降对称）
			bIsAirborne = false;
		}
		// 上升撞头：位置连续，继续按抛物线下落段推进
	}
	else
	{
		// 贴地态：向下小步吸附——跟随坡面地形；探测落空（走出平台边缘）→ 转空中自由落体
		FHitResult SnapHit;
		AddActorWorldOffset(FVector(0.f, 0.f, -GroundSnapDistance), true, &SnapHit);
		if (!SnapHit.bBlockingHit)
		{
			bIsAirborne = true;
			AirborneTime = 0.f;
			AirborneVerticalVelocity = 0.f;
		}
	}

	// 点选移动：逐帧朝目标推进，进入 10cm 阈值后停止（防末端抖动）
	if (bHasMoveTarget)
	{
		FVector ToTarget = MoveTargetLocation - GetActorLocation();
		ToTarget.Z = 0.f;
		if (ToTarget.SizeSquared() <= 100.f)
		{
			bHasMoveTarget = false;
			return;
		}
		AddMovementInput(ToTarget.GetSafeNormal());
	}
}

void AILTopDownPawn::Move(FVector2D Axis)
{
	// 以 Pawn 自身偏航为基准取前/右方向（投影到水平面）：W 恒为屏幕上方，
	// 不受 Player Start 出生朝向影响（相机固定挂载于 Pawn，屏幕上方=自身前向的水平投影）
	const FRotator YawOnlyRotation(0.f, GetActorRotation().Yaw, 0.f);
	AddMovementInput(YawOnlyRotation.RotateVector(FVector::ForwardVector), Axis.Y);
	AddMovementInput(YawOnlyRotation.RotateVector(FVector::RightVector), Axis.X);
}

void AILTopDownPawn::Jump()
{
	// 仅地面状态可起跳；空中重复触发无效
	if (bIsAirborne)
	{
		return;
	}
	bIsAirborne = true;
	AirborneTime = 0.f;
	AirborneVerticalVelocity = JumpVelocity;
}

bool AILTopDownPawn::MoveToScreenPosition(const FVector2D& ScreenPosition)
{
	const APlayerController* PlayerController = Cast<APlayerController>(Controller);
	if (PlayerController == nullptr)
	{
		return false;
	}

	FVector WorldOrigin;
	FVector WorldDirection;
	if (!PlayerController->DeprojectScreenPositionToWorld(ScreenPosition.X, ScreenPosition.Y, WorldOrigin, WorldDirection))
	{
		return false;
	}

	// 与 Z=0 地面平面求交：T = -Origin.Z / Dir.Z；射线平行或背向地面均无效
	if (FMath::IsNearlyZero(WorldDirection.Z))
	{
		return false;
	}
	const float IntersectionT = -WorldOrigin.Z / WorldDirection.Z;
	if (IntersectionT <= 0.f)
	{
		return false;
	}

	MoveTargetLocation = WorldOrigin + WorldDirection * IntersectionT;
	bHasMoveTarget = true;
	return true;
}
