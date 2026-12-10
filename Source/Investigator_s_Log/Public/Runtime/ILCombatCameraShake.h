#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "ILCombatCameraShake.generated.h"

class APlayerController;
struct FMinimalViewInfo;

/**
 * 战斗冲击感用的屏幕震动。
 *
 * 实现方式：挂到本地玩家的 PlayerCameraManager 上做一次性相机修饰器，
 * 在持续时间内对相机位置与滚转叠加衰减正弦偏移，播完自动移除。
 * 选择该方案而非自定义 UCameraShakeBase + WaveOscillator 的原因是：
 * 后者位于 EngineCameras 插件模块且为 MinimalAPI，需额外引入模块依赖；
 * 本类只依赖 Engine 模块，零美术资产、零插件依赖。
 */
UCLASS(Blueprintable)
class INVESTIGATOR_S_LOG_API UILCombatCameraShake : public UCameraModifier
{
	GENERATED_BODY()

public:
	/** 构造函数：不做额外初始化，强度与时长由 Play 运行时写入。 */
	UILCombatCameraShake();

	/**
	 * 在本地玩家相机上播放一次震动。
	 * 同一时刻只保留一个实例，重复调用会重置参数而非叠加，避免镜头被甩飞。
	 * @param PC 目标玩家控制器；非本地控制器或相机管理器缺失时静默返回
	 * @param InStrength 震动强度倍率，1.0 为基准（约 6cm 位移 + 1.5 度滚转）
	 * @param InDuration 震动持续时长（秒），内部下限截断为 0.05 秒
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	static void Play(APlayerController* PC, float InStrength = 1.f, float InDuration = 0.45f);

	/**
	 * 每帧修改相机视图。
	 * @param DeltaTime 本帧时间增量
	 * @param InOutPOV 待修改的相机视图，直接叠加偏移
	 * @return 是否实际修改了相机；震动结束后返回 false 并自动移除自身
	 */
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

protected:
	/** 震动强度倍率（1.0 = 基准振幅）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shake")
	float Strength = 1.f;

	/** 震动持续时长（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shake")
	float Duration = 0.45f;

private:
	/** 已播放时长，用于计算衰减进度。 */
	float Elapsed = 0.f;
};