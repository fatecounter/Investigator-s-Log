#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ILLevelPortal.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

/**
 * 关卡传送门：玩家走进触发盒即切关（无需按键）。
 *
 * 与 AILNarrativeAnchor 的分工：锚点负责「按 E 启动对话」，本类只负责跨关卡移动。
 * 切关走 UILGameSessionSubsystem::RequestLevelSwitch 广播，而不是直接 OpenLevel——
 * 这样由 AILPlayerController 统一执行黑屏淡入淡出，避免切关瞬间画面硬切。
 */
UCLASS()
class INVESTIGATOR_S_LOG_API AILLevelPortal : public AActor
{
	GENERATED_BODY()

public:
	AILLevelPortal();

	/**
	 * 目标关卡名。必须填完整包名（不带 .umap 后缀），例如：
	 *   /Game/Myproject/Levels/1-2
	 *   /Game/Myproject/Levels/1/1
	 * 短名解析依赖搜索路径，且本项目的关卡短名含连字符，可靠性不足。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portal")
	FName TargetLevelName;

	/**
	 * 进入关卡后多久才允许触发（秒）。
	 * 必须大于 0：防止「从 A 门切到 B 关，B 关出生点恰好落在出口门范围内」导致立刻被传回去的死循环。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portal", meta = (ClampMin = "0.0"))
	float ActivationDelay = 1.0f;

	/** 触发一次后是否永久禁用，避免同帧/连续多次 Overlap 重复请求切关。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portal")
	bool bBlockReentry = true;

protected:
	virtual void BeginPlay() override;

	/** 延迟回调：延时结束后才允许触发，避开切关瞬间的出生点重叠。 */
	void EnablePortal();

	/**
	 * 触发盒 Overlap 回调：校验目标 Actor 是玩家 Pawn 后请求切关。
	 * @param OverlappedComponent 触发盒自身
	 * @param OtherActor 进入触发盒的 Actor
	 * @param OtherComp 对方组件
	 * @param OtherBodyIndex 物理体索引
	 * @param bFromSweep 是否由扫掠触发
	 * @param SweepResult 扫掠命中结果
	 */
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
		const FHitResult& SweepResult);

	/** 触发盒（根组件）：只对 Pawn 通道做 Overlap，避免被场景物件误触。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> TriggerBox;

	/** 可选外观模型；不参与碰撞，仅用于在关卡里定位可见。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

private:
	/** 激活延迟定时器句柄。 */
	FTimerHandle ActivationTimerHandle;

	/** 是否已过激活延迟（未激活时的 Overlap 一律忽略）。 */
	bool bPortalArmed = false;

	/** 是否已触发过（配合 bBlockReentry 防止重复切关）。 */
	bool bTriggered = false;
};