#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "ILTopDownPawn.generated.h"

class UBoxComponent;
class UCameraComponent;
class UFloatingPawnMovement;
class USkeletalMeshComponent;

/**
 * 俯视角观察者 Pawn：固定俯视相机 + 平面移动（WASD / 鼠标点选）。
 * 有意不用 Character（省去胶囊体复杂度），FloatingPawnMovement 足够；跳跃/坠落由 Tick 两态状态机驱动（贴地吸附↔空中解析抛物线）；
 * 相机以固定偏移挂载（俯视 -60°、抬高 900），避免对 SpringArm 头文件的引擎版本路径依赖。
 */
UCLASS()
class AILTopDownPawn : public APawn
{
	GENERATED_BODY()

public:
	AILTopDownPawn();

	/**
	 * 平面移动输入（WASD 键盘方案）。
	 * @param Axis X 为左右（世界右向量），Y 为前后（世界前向量）
	 */
	UFUNCTION(BlueprintCallable, Category = "Movement")
	void Move(FVector2D Axis);

	/**
	 * 点选移动：把屏幕坐标反投影为世界射线，与地面 Z=0 平面求交作为移动目标。
	 * @param ScreenPosition 鼠标屏幕坐标
	 * @return 成功设置移动目标返回 true；反投影失败或射线不朝地面返回 false
	 */
	UFUNCTION(BlueprintCallable, Category = "Movement")
	bool MoveToScreenPosition(const FVector2D& ScreenPosition);

	/**
	 * 跳跃：仅贴地状态可触发；空中重复调用无效。
	 */
	UFUNCTION(BlueprintCallable, Category = "Movement")
	void Jump();

	/**
	 * 当前水平速度占最大速度的比率，供动画蓝图做 Idle↔Walk 姿态混合。
	 * @return 0~1 的归一化速度；移动组件缺失或最大速度为 0 时返回 0
	 */
	UFUNCTION(BlueprintPure, Category = "Movement")
	float GetSpeedRatio() const;

	/** 是否让角色模型朝移动方向转身（关闭后模型朝向固定不动）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Visual")
	bool bFaceMoveDirection = true;

	/** 转身插值速度：越大转向越快；0 表示瞬间对齐移动方向。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Visual", meta = (ClampMin = "0"))
	float TurnInterpSpeed = 10.f;

	/**
	 * 模型基准朝向修正（度）：模型默认面朝 +X 时为 0，面朝 +Y 时设 -90，面朝 -Y 时设 90。
	 * 用于校正不同美术资源的绑定朝向，避免出现侧身或倒退行走。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Visual")
	float MeshYawOffset = 0.f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 俯视相机（固定偏移：抬高 900、俯角 -60°）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** 平面移动组件（无重力）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Movement")
	TObjectPtr<UFloatingPawnMovement> MovementComponent;

	/**
	 * 角色模型组件（BeginPlay 时从子组件中自动捕获，指向蓝图子类里放置的 SkeletalMesh）。
	 * 仅用于驱动转身，不参与碰撞与移动。
	 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> VisualMesh;

	/** 是否在空中（跳跃后落地前）；暴露给蓝图用于空中姿态动画分支。 */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	bool bIsAirborne = false;

	/** 滞空累计时间（秒）；解析抛物线的自变量 t。 */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	float AirborneTime = 0.f;

	/** 起跳初速（cm/s）——解析抛物线 z(t)=v0*t-0.5*g*t^2 的 v0；对应滞空约 0.57 秒、跳跃高度约 80cm。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "100"))
	float JumpVelocity = 560.f;

	/** 重力倍率（世界重力 980 cm/s² 的倍数）；有效重力 1960 cm/s²，与 JumpVelocity 共同决定滞空时长 T=2v0/g。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0.1"))
	float GravityScale = 2.0f;

	/** 当前空中抛物线的初速（cm/s）：跳跃=JumpVelocity；走出边缘坠落=0。 */
	float AirborneVerticalVelocity = 0.f;

private:
	/** 点选移动目标点（Z 恒为 0 平面上的交点）。 */
	FVector MoveTargetLocation = FVector::ZeroVector;

	/** 是否存在有效点选目标。 */
	bool bHasMoveTarget = false;
};