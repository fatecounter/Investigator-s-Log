#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ILCombatCameraActor.generated.h"

class UCameraComponent;
class USpringArmComponent;

/**
 * 战斗专用相机 Actor。
 *
 * 三个固定机位（对峙全景 / 过肩 / 终局特写）由战斗导演组件按需调用；
 * 机位之间的平滑过渡交给 PlayerController 的 SetViewTargetWithBlend，
 * 本类只负责「摆到某个位置」，既不自己插值也不依赖 Sequencer 资产，
 * 因此不需要在编辑器里创建任何动画或关卡序列。
 */
UCLASS()
class INVESTIGATOR_S_LOG_API AILCombatCameraActor : public AActor
{
	GENERATED_BODY()

public:
	/** 构造：建立「吊臂 + 相机」两级结构，并关闭吊臂碰撞以免贴墙时相机被推开。 */
	AILCombatCameraActor();

	/** 逐帧推进命中震屏的衰减位移。 */
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * 摆到对峙全景机位：从阵线侧面斜上方同时收进双方。
	 * @param InCenter     战斗中心点（双方阵线中点）
	 * @param InFacingDir  我方朝向敌方的水平方向
	 * @param InLineWidth  双方阵线的总宽度，人数越多该值越大，相机会自动退远
	 */
	void FrameShowdown(const FVector& InCenter, const FVector& InFacingDir, float InLineWidth);

	/**
	 * 摆到过肩机位：从攻击方斜后上方看向目标，让玩家看清是谁打谁。
	 * @param InAttackerLocation 攻击方世界坐标
	 * @param InTargetLocation   受击方世界坐标
	 */
	void FrameOverShoulder(const FVector& InAttackerLocation, const FVector& InTargetLocation);

	/**
	 * 摆到终局特写机位：贴近焦点单位，斜前方回看。
	 * @param InFocusLocation 焦点单位世界坐标
	 * @param InFacingDir     我方朝向敌方的水平方向（用于决定从哪侧回看）
	 */
	void FrameCloseUp(const FVector& InFocusLocation, const FVector& InFacingDir);

	/**
	 * 触发一次命中震屏（幅度取历史最大值，时长覆盖为本次时长）。
	 * @param InAmplitude 最大偏移量（厘米）
	 * @param InDuration  持续时间（秒），低于 0.05 秒会被截断
	 */
	void AddImpactShake(float InAmplitude, float InDuration);

	/** 供导演组件在需要时直接操作相机（例如追加后期效果）。 */
	UCameraComponent* GetCameraComponent() const { return Camera; }

protected:
	/** 相机吊臂：承担机位距离与俯角。 */
	UPROPERTY(VisibleAnywhere, Category = "Combat|Camera")
	TObjectPtr<USpringArmComponent> SpringArm;

	/** 实际出画面的相机组件。 */
	UPROPERTY(VisibleAnywhere, Category = "Combat|Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** 对峙全景的吊臂长度。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float ShowdownArmLength = 620.f;

	/** 对峙全景机位的离地高度。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float ShowdownHeight = 420.f;

	/** 对峙全景机位的俯角（负值表示向下看）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float ShowdownPitch = -28.f;

	/** 对峙全景机位相对阵线侧面的额外留白。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float ShowdownSideMargin = 60.f;

	/** 过肩机位的吊臂长度。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float ShoulderArmLength = 300.f;

	/** 过肩机位相对攻击者的后撤距离。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float ShoulderBackOffset = 160.f;

	/** 过肩机位相对攻击者的抬升高度。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float ShoulderHeight = 120.f;

	/** 终局特写的吊臂长度。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float CloseUpArmLength = 200.f;

	/** 终局特写机位的离地高度。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Camera")
	float CloseUpHeight = 110.f;

private:
	/** 命中震屏的剩余时长。 */
	float ShakeRemainingTime = 0.f;

	/** 命中震屏的本次总时长（用于计算衰减比例）。 */
	float ShakeTotalTime = 0.f;

	/** 命中震屏的最大幅度（厘米）。 */
	float ShakeAmplitude = 0.f;

	/** 震屏相位种子：每次触发换一个，避免每场震法完全一致。 */
	float ShakePhase = 0.f;

	/** 震屏偏移是否正在生效，false 时 Tick 直接返回。 */
	bool bShakeActive = false;
};
