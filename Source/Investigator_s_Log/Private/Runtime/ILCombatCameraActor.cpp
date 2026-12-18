#include "Runtime/ILCombatCameraActor.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"

AILCombatCameraActor::AILCombatCameraActor()
{
	PrimaryActorTick.bCanEverTick = true;

	// 吊臂作为根组件：机位距离与俯角都由它承担，切换机位只需改这两个参数
	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->TargetArmLength = ShowdownArmLength;
	SpringArm->bDoCollisionTest = false;          // 战斗相机不应被墙体推近
	SpringArm->bEnableCameraLag = false;          // 位置切换靠 ViewTarget 混合，不需要吊臂再滞后
	// 注意：不要开启 SetUsingAbsoluteRotation——那会让吊臂忽略 Actor 旋转，
	// 导致各机位的 SetActorRotation 全部失效、镜头永远朝世界 +X
	RootComponent = SpringArm;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
}

void AILCombatCameraActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bShakeActive || !SpringArm)
	{
		return;
	}

	ShakeRemainingTime -= DeltaSeconds;
	if (ShakeRemainingTime <= 0.f)
	{
		// 结束时必须显式归零，否则最后一次偏移会残留导致镜头歪着
		ShakeRemainingTime = 0.f;
		ShakeAmplitude = 0.f;
		bShakeActive = false;
		SpringArm->SetRelativeLocation(FVector::ZeroVector);
		return;
	}

	// 线性衰减：命中瞬间最猛，退场时自然收敛，不需要额外缓动曲线
	const float Alpha = ShakeRemainingTime / FMath::Max(KINDA_SMALL_NUMBER, ShakeTotalTime);
	const float CurrentAmplitude = ShakeAmplitude * Alpha;

	const UWorld* World = GetWorld();
	const float TimeSeconds = World ? World->GetTimeSeconds() : 0.f;

	// 三轴用不同频率的正弦叠加，避免相机沿一条直线来回移动显得机械
	const FVector Offset(
		FMath::Sin(TimeSeconds * 47.f + ShakePhase) * CurrentAmplitude,
		FMath::Cos(TimeSeconds * 61.f + ShakePhase) * CurrentAmplitude,
		FMath::Sin(TimeSeconds * 73.f + ShakePhase) * CurrentAmplitude * 0.6f);

	SpringArm->SetRelativeLocation(Offset);
}

void AILCombatCameraActor::FrameShowdown(const FVector& InCenter, const FVector& InFacingDir, float InLineWidth)
{
	if (!SpringArm)
	{
		return;
	}

	const FVector FlatDir = FVector(InFacingDir.X, InFacingDir.Y, 0.f).GetSafeNormal();
	const FVector UseDir = FlatDir.IsNearlyZero() ? FVector::ForwardVector : FlatDir;
	// 阵线的「右」方向：从上方看是朝向的顺时针 90 度
	const FVector RightDir = FVector::CrossProduct(FVector::UpVector, UseDir).GetSafeNormal();

	// 站在阵线侧面并随阵线宽度后退，人数多时双方仍能同时进画面
	const FVector Location = InCenter
		+ RightDir * (FMath::Max(InLineWidth, 0.f) * 0.5f + ShowdownSideMargin)
		+ FVector(0.f, 0.f, ShowdownHeight);

	SetActorLocation(Location);

	// 朝向只取偏航角：俯仰交给 SpringArm，避免两处叠加导致镜头过度朝下
	FRotator LookRotation = (InCenter - Location).Rotation();
	LookRotation.Pitch = 0.f;
	LookRotation.Roll = 0.f;
	SetActorRotation(LookRotation);

	SpringArm->TargetArmLength = ShowdownArmLength;
	SpringArm->SetRelativeRotation(FRotator(ShowdownPitch, 0.f, 0.f));
}

void AILCombatCameraActor::FrameOverShoulder(const FVector& InAttackerLocation, const FVector& InTargetLocation)
{
	if (!SpringArm)
	{
		return;
	}

	const FVector ToTarget = (InTargetLocation - InAttackerLocation).GetSafeNormal2D();
	const FVector UseDir = ToTarget.IsNearlyZero() ? FVector::ForwardVector : ToTarget;

	// 站在攻击者斜后上方，让攻击方占画面一侧、受击方落在视线中心
	const FVector Location = InAttackerLocation
		- UseDir * ShoulderBackOffset
		+ FVector(0.f, 0.f, ShoulderHeight);

	SetActorLocation(Location);

	// 朝向只取偏航角：俯仰交给 SpringArm，避免两处叠加导致镜头过度朝下
	FRotator LookRotation = (InTargetLocation + FVector(0.f, 0.f, 40.f) - Location).Rotation();
	LookRotation.Pitch = 0.f;
	LookRotation.Roll = 0.f;
	SetActorRotation(LookRotation);

	SpringArm->TargetArmLength = ShoulderArmLength;
	SpringArm->SetRelativeRotation(FRotator(-8.f, 0.f, 0.f));
}

void AILCombatCameraActor::FrameCloseUp(const FVector& InFocusLocation, const FVector& InFacingDir)
{
	if (!SpringArm)
	{
		return;
	}

	const FVector FlatDir = FVector(InFacingDir.X, InFacingDir.Y, 0.f).GetSafeNormal();
	const FVector UseDir = FlatDir.IsNearlyZero() ? FVector::ForwardVector : FlatDir;

	// 从焦点斜前方回看：与角色朝向错开一点，避免纯正面呆照
	const FVector Location = InFocusLocation
		- UseDir * (CloseUpArmLength * 0.5f)
		+ FVector(0.f, 0.f, CloseUpHeight);

	SetActorLocation(Location);

	// 朝向只取偏航角：俯仰交给 SpringArm，避免两处叠加导致镜头过度朝下
	FRotator LookRotation = (InFocusLocation + FVector(0.f, 0.f, 60.f) - Location).Rotation();
	LookRotation.Pitch = 0.f;
	LookRotation.Roll = 0.f;
	SetActorRotation(LookRotation);

	SpringArm->TargetArmLength = CloseUpArmLength;
	SpringArm->SetRelativeRotation(FRotator(-10.f, 0.f, 0.f));
}

void AILCombatCameraActor::AddImpactShake(float InAmplitude, float InDuration)
{
	if (InAmplitude <= 0.f || InDuration <= 0.f)
	{
		return;
	}

	// 幅度取历史最大值、时长直接覆盖：连打时如果叠加幅度，相机会被甩飞
	ShakeAmplitude = FMath::Max(ShakeAmplitude, InAmplitude);
	ShakeTotalTime = FMath::Max(InDuration, 0.05f);
	ShakeRemainingTime = ShakeTotalTime;
	ShakePhase = FMath::FRandRange(0.f, 2.f * PI);
	bShakeActive = true;
}
