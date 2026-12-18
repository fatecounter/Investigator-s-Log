#include "Runtime/ILAnimNotify_CombatHit.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"

namespace
{
	/** 战斗导演组件上对应的反射函数名（必须是 UFUNCTION 才能被 ProcessEvent 调用）。 */
	const FName CombatHitFunctionName(TEXT("HandleCombatHitNotify"));

	/**
	 * 在单个对象上尝试触发命中回调。
	 * @return 找到并调用了目标函数时返回 true
	 */
	bool TryDispatchToObject(UObject* InObject)
	{
		if (InObject == nullptr)
		{
			return false;
		}

		UFunction* Function = InObject->FindFunction(CombatHitFunctionName);
		if (Function == nullptr)
		{
			return false;
		}

		// 命中回调无参数，直接传空参数块
		InObject->ProcessEvent(Function, nullptr);
		return true;
	}
}

void UILAnimNotify_CombatHit::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (MeshComp == nullptr)
	{
		return;
	}

	AActor* Owner = MeshComp->GetOwner();
	if (Owner == nullptr)
	{
		return;
	}

	// 参战者可能自带导演组件，也可能是导演组件挂在控制器上，两处都尝试
	if (TryDispatchToObject(Owner))
	{
		return;
	}

	if (Owner->GetInstigatorController() != nullptr)
	{
		TryDispatchToObject(Owner->GetInstigatorController());
	}

	// 都找不到属正常情况（例如在动画编辑器预览窗口里播动作），静默返回即可，
	// 避免在预览时刷日志掩盖真正的演出问题。
}

FString UILAnimNotify_CombatHit::GetNotifyName_Implementation() const
{
	return TEXT("CombatHit");
}
