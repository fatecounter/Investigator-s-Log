#include "Runtime/ILCombatCameraShake.h"

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

UILCombatCameraShake::UILCombatCameraShake()
{
	// 震动结束后由 ModifyCamera 自行调用 DisableModifier 退场，
	// 不需要引擎再按 AlphaInTime/AlphaOutTime 做额外淡入淡出。
	AlphaInTime = 0.f;
	AlphaOutTime = 0.f;
}

void UILCombatCameraShake::Play(APlayerController* PC, float InStrength, float InDuration)
{
	if (PC == nullptr || !PC->IsLocalController())
	{
		return;
	}

	APlayerCameraManager* CameraManager = PC->PlayerCameraManager;
	if (CameraManager == nullptr)
	{
		// 相机管理器尚未创建（极少见于 PC 初始化阶段），直接放弃本次震动，
		// 不缓存重试：战斗演出属于即时反馈，延后播放反而错位。
		return;
	}

	// 同一时刻只保留一个震动实例：连续触发时重置参数，避免多个修饰器叠加把镜头甩出画面。
	if (UCameraModifier* Existing = CameraManager->FindCameraModifierByClass(UILCombatCameraShake::StaticClass()))
	{
		CameraManager->RemoveCameraModifier(Existing);
	}

	UILCombatCameraShake* Shake = Cast<UILCombatCameraShake>(
		CameraManager->AddNewCameraModifier(UILCombatCameraShake::StaticClass()));
	if (Shake == nullptr)
	{
		return;
	}

	Shake->Strength = FMath::Max(0.f, InStrength);
	Shake->Duration = FMath::Max(0.05f, InDuration);
	Shake->Elapsed = 0.f;
}

bool UILCombatCameraShake::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	Elapsed += DeltaTime;

	const float Progress = Elapsed / Duration;
	if (Progress >= 1.f)
	{
		// 播完立即摘除自身，避免长期挂在相机管理器上每帧空转。
		DisableModifier(true);
		return false;
	}

	// 平方衰减：开头最猛、尾部平滑收敛，比线性衰减更接近「被撞了一下」的手感。
	const float Decay = FMath::Square(1.f - Progress) * Strength;

	// 三个轴使用不同频率与相位，避免整体呈现为「平移抖动」而非震动。
	const float T = Elapsed;
	const float OffsetX = FMath::Sin(T * 220.f) * 3.0f * Decay;
	const float OffsetY = FMath::Sin(T * 190.f + 1.3f) * 3.0f * Decay;
	const float OffsetZ = FMath::Sin(T * 250.f + 2.1f) * 1.6f * Decay;
	const float RollOffset = FMath::Sin(T * 210.f + 0.7f) * 0.8f * Decay;

	InOutPOV.Location += FVector(OffsetX, OffsetY, OffsetZ);
	InOutPOV.Rotation.Roll += RollOffset;

	return true;
}