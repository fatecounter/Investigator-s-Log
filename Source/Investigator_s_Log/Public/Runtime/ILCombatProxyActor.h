#pragma once

#include "CoreMinimal.h"
#include "Core/ILCombatTypes.h"
#include "GameFramework/Actor.h"
#include "ILCombatProxyActor.generated.h"

class UAnimMontage;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * 战斗临时替身。
 *
 * 关卡里找不到与战斗单位对应的 NPC Actor 时（例如敌人模板只有数据、场景里没摆实体），
 * 由战斗导演组件临时生成一个替身来承载站位位移与受击表演，战斗结束即销毁。
 *
 * 设计上只依赖骨架网格组件，不参与交互射线，也不启用物理，
 * 避免「战斗一开始替身就掉出世界」这类与移动组件相关的问题。
 */
UCLASS()
class INVESTIGATOR_S_LOG_API AILCombatProxyActor : public AActor
{
	GENERATED_BODY()

public:
	/** 构造：建立骨架网格根组件，关闭碰撞与物理。 */
	AILCombatProxyActor();

	/**
	 * 按战斗单位定义初始化替身。
	 * @param InDef 战斗单位定义（取 UnitId 用于日志与调试）
	 */
	void SetupFromUnit(const FILCombatantDef& InDef);

	/**
	 * 播放战斗蒙太奇。
	 * @param InMontage 目标蒙太奇，可为空
	 * @return 成功播放返回 true；无蒙太奇或无 AnimInstance 时返回 false（调用方走降级演出）
	 */
	bool PlayCombatMontage(UAnimMontage* InMontage);

	/**
	 * 受击反馈：一次短促的缩放脉冲（无动画资产时的兜底表现）。
	 * @param InStrength 强度 0~1，越大缩放越明显
	 */
	void PlayHitReact(float InStrength);

	/** 供导演组件在需要时直接访问网格（例如替换模型）。 */
	USkeletalMeshComponent* GetMeshComponent() const { return MeshComp; }

	/** 本替身对应的战斗单位标识。 */
	FName GetUnitId() const { return UnitId; }

protected:
	/** 承载模型与动画的骨架网格组件（同时作为根组件）。 */
	UPROPERTY(VisibleAnywhere, Category = "Combat")
	TObjectPtr<USkeletalMeshComponent> MeshComp;

	/**
	 * 无骨骼网格时的可见占位（引擎基础形状）。
	 * 替身默认没有任何外观资产，若不加占位就会在战斗中完全隐身；
	 * 将来若通过 SetupFromUnit 指定了真实骨骼网格，应在此处把占位隐藏。
	 */
	UPROPERTY(VisibleAnywhere, Category = "Combat")
	TObjectPtr<UStaticMeshComponent> PlaceholderMesh;

	/** 对应的战斗单位标识。 */
	UPROPERTY()
	FName UnitId;
};
