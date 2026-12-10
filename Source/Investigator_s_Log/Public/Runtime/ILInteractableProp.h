#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Runtime/ILInteractable.h"
#include "ILInteractableProp.generated.h"

class UStaticMeshComponent;

/**
 * 通用可交互调查点。
 *
 * 把「悬停显示提示 + 按 E 进入指定对话节点」固化成 C++ 实现，
 * 关卡内只需放置本 Actor 并填写 Interact Prompt / Start Node Id 两个字段，
 * 不必在蓝图事件图表里连线，降低复制蓝图导致的「指向别人的对话」一类错误。
 *
 * 用法：放置 Actor → Interact Prompt 填中文提示 → Start Node Id 填对话表行名。
 */
UCLASS(Blueprintable)
class INVESTIGATOR_S_LOG_API AILInteractableProp : public AActor, public IILInteractable
{
	GENERATED_BODY()

public:
	/** 构造函数：创建静态网格组件作为根，并把碰撞预设设为 BlockAllDynamic。 */
	AILInteractableProp();

	//~ Begin IILInteractable
	/**
	 * 返回悬停时显示的交互提示文本。
	 * @return Interact Prompt 字段的值；未配置时为空文本
	 */
	virtual FText GetInteractPrompt_Implementation() const override;

	/**
	 * 玩家按下交互键时进入配置的对话节点。
	 * @param Controller 发起交互的玩家控制器（本实现不直接使用，仅满足接口签名）
	 */
	virtual void OnInteract_Implementation(AILPlayerController* Controller) override;
	//~ End IILInteractable

protected:
	/**
	 * 调查点的可视/碰撞网格。
	 * 设为根组件使 Actor 变换直接作用于网格；若关卡内已有美术模型，
	 * 可把 Static Mesh 留空，只保留碰撞盒用于交互射线命中。
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interactable")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	/** 悬停时显示给玩家的提示文本，例如「查看地上的纹章」。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interactable")
	FText InteractPrompt;

	/** 交互后进入的对话节点 ID，必须是对话表中的行名（如 Warehouse_Emblem）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interactable")
	FName StartNodeId;

	/**
	 * 交互一次后是否禁止再次交互。
	 * 默认 false：重复交互只会重进同一对话节点；线索去重由会话子系统的 GrantClue 负责。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interactable")
	bool bConsumeOnInteract = false;

private:
	/** 是否已被交互过（与 bConsumeOnInteract 配合使用）。 */
	bool bHasBeenInteracted = false;
};