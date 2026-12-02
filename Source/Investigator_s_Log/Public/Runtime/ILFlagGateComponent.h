#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ILFlagGateComponent.generated.h"

/**
 * 剧情标记门控组件：按剧情标记控制宿主 Actor 的可见性与碰撞。
 *
 * 用途：需要「满足某个剧情条件后角色才登场」时，把本组件挂到该 Actor 上，
 * 填上标记名即可，无需在蓝图里手连「查标记 → 分支 → 隐藏/显示」的逻辑。
 *
 * 工作机制：
 * - BeginPlay 时查询一次标记，决定初始可见状态（覆盖「读档 / 重进关卡」的情况）；
 * - 初始不满足时订阅会话的 OnDialogueNodeChanged，在对话推进后重新查询；
 * - 条件满足后立即退订，保证只在需要时被动检查，不占用每帧开销。
 */
UCLASS(ClassGroup = (IL), meta = (BlueprintSpawnableComponent))
class INVESTIGATOR_S_LOG_API UILFlagGateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UILFlagGateComponent();

	/**
	 * 需要的剧情标记名（对应 UILGameSessionSubsystem::SetFlag 写入的标记）。
	 * 留空时本组件完全不工作，不会改动宿主 Actor 的可见性——避免误挂组件时把角色弄成隐形。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flag Gate")
	FName RequiredFlag;

	/**
	 * 标记未满足时的默认表现。
	 * true：标记未满足 → 隐藏（默认，适用于「剧情推进后才登场」的角色）；
	 * false：标记未满足 → 显示，标记满足后才隐藏（适用于「剧情推进后消失」的角色）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flag Gate")
	bool bHideUntilFlagSet = true;

	/**
	 * 隐藏时是否同时关闭碰撞。
	 * 默认 true：SetActorHiddenInGame 只影响渲染、不影响碰撞，
	 * 若不关闭碰撞会出现「看不见但交互射线仍能命中」的诡异表现。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flag Gate")
	bool bDisableCollisionWhenHidden = true;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * 对话推进到新节点时回调（订阅 FILOnDialogueNodeChanged）。
	 * @param NodeId 当前进入的对话节点 ID；本实现不区分节点，只看标记是否已满足
	 */
	UFUNCTION()
	void HandleDialogueNodeChanged(FName NodeId);

	/**
	 * 按标记满足情况刷新宿主 Actor 的可见性与碰撞。
	 * @param bFlagSatisfied 标记当前是否已满足
	 */
	void ApplyState(bool bFlagSatisfied);

private:
	/** 是否已订阅 OnDialogueNodeChanged（防重复绑定，并在 EndPlay 据此解绑）。 */
	bool bBoundToSession = false;
};