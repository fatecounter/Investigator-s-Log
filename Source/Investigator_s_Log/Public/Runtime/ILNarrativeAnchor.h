#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Runtime/ILInteractable.h"
#include "ILNarrativeAnchor.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class AILPlayerController;

/**
 * 叙事锚点：摆在关卡里的「入口交互物」，一个实例同时承担两件事——
 * 1) 进入关卡后延迟播放入场旁白（可选，填 BeginPlayNarrationSceneId 才生效）；
 * 2) 玩家悬停时显示交互提示、按下交互键启动指定对话节点。
 *
 * 存在意义：替代「新建蓝图 Actor + 类设置挂接口 + 手动覆写接口事件」那套流程，
 * 直接在 C++ 里实现 IILInteractable，避免蓝图接口事件在覆写列表中搜不到 / 复制蓝图后事件丢失的问题。
 * 根组件用带尺寸的碰撞盒并显式设 BlockAllDynamic：交互射线走 ECC_Visibility，
 * 而 StaticMesh/SkeletalMesh 默认是 NoCollision，直接当根会导致悬停无提示、按键无反应。
 */
UCLASS()
class INVESTIGATOR_S_LOG_API AILNarrativeAnchor : public AActor, public IILInteractable
{
	GENERATED_BODY()

public:
	AILNarrativeAnchor();

	/** 按交互键时启动的对话节点 ID（对话表行名）；为空表示本锚点只播旁白、不提供交互。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Narrative")
	FName DialogueNodeId;

	/** 悬停提示文本（如「推门进入海雾酒馆」）；仅在 DialogueNodeId 非空时显示。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Narrative")
	FText InteractPrompt;

	/** 进入关卡时要请求的入场旁白区域键（对应旁白表 SceneId 列）；为空则不播旁白。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Narrative")
	FName BeginPlayNarrationSceneId;

	/** 入场旁白延迟秒数：需晚于 PC 开场淡入（0.6s）与旁白默认启动延迟（0.7s），否则字幕会压在黑屏里。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Narrative", meta = (ClampMin = "0.0"))
	float BeginPlayNarrationDelay = 1.5f;

	/**
	 * 交互提示文本（IILInteractable 实现）。
	 * @return 配置的提示文本；未配置对话节点时返回空文本，让 HUD 不显示提示
	 */
	virtual FText GetInteractPrompt_Implementation() const override;

	/**
	 * 执行交互：启动本锚点配置的对话节点（IILInteractable 实现）。
	 * @param InController 发起交互的玩家控制器；本实现不使用它，仅保持接口签名一致
	 */
	virtual void OnInteract_Implementation(AILPlayerController* InController) override;

protected:
	virtual void BeginPlay() override;

	/** 延迟回调：向 GameMode 请求入场旁白。 */
	void PlayBeginPlayNarration();

	/** 交互碰撞盒（根组件）：即使不填外观模型，也能保证交互射线命中本 Actor。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> CollisionBox;

	/** 可选外观模型；不参与碰撞，避免与根碰撞盒叠加出两次命中。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

private:
	/** 入场旁白延迟定时器句柄（成员持有，便于销毁时自动清理）。 */
	FTimerHandle NarrationTimerHandle;
};