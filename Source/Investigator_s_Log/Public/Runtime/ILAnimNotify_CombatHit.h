#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "ILAnimNotify_CombatHit.generated.h"

/**
 * 攻击蒙太奇上的「命中帧」通知。
 *
 * 挂在攻击动画的关键帧位置：动画播到该帧时回调战斗导演，让受击抖动、飘字与
 * 伤害数字与动作同步，而不是靠固定时长猜测。
 *
 * 这里刻意通过反射查找 HandleCombatHitNotify，而不是直接依赖导演组件的类型：
 * 动画层不应反向依赖演出层，同时也能让本类在导演组件尚未接入时正常编译与预览。
 */
UCLASS(meta = (DisplayName = "Combat Hit"))
class INVESTIGATOR_S_LOG_API UILAnimNotify_CombatHit : public UAnimNotify
{
	GENERATED_BODY()

public:
	/**
	 * 动画播到本通知时触发。
	 * @param MeshComp       播放该动画的骨架网格组件
	 * @param Animation      所属动画资源
	 * @param EventReference 通知事件上下文
	 */
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	/** 在蒙太奇编辑器的通知轨道上显示的名称。 */
	virtual FString GetNotifyName_Implementation() const override;
};
