#pragma once

#include "CoreMinimal.h"
#include "Core/ILCombatTypes.h"
#include "UI/ILUserWidgetBase.h"
#include "ILCombatCommandWidget.generated.h"

class UButton;
class UTextBlock;

/**
 * 玩家下达战斗指令时广播：命令类型 + 目标在本阵营内的索引。
 * 防御与逃跑不需要目标，索引为 INDEX_NONE。
 */
DECLARE_DELEGATE_TwoParams(FILOnCombatCommandChosen, EILCombatCommand, int32);

/**
 * 玩家发动战斗特技时广播：技能类型 + 目标在本阵营内的索引。
 * 格挡姿态不需要目标，索引为 INDEX_NONE。
 */
DECLARE_DELEGATE_TwoParams(FILOnCombatSkillChosen, EILCombatSkill, int32);

/**
 * 精简战斗 HUD（手动回合制专用）。
 *
 * 只显示文字状态与结果，并提供攻击/防御/逃跑、三个固定特技与目标切换入口；
 * 与旧的 UILCombatWidget（全屏回放面板）并存且互不依赖 —— 旧面板的回放逻辑一行不改。
 *
 * 本类刻意不引用战斗导演组件类型：指令通过 OnCommandChosen / OnSkillChosen 委托向外广播，
 * 显示内容通过 Set*** 系列方法由外部推送。这样 UI 与演出层解耦，也便于单独预览。
 *
 * 所有控件均为 BindWidgetOptional：WBP 里一个控件都不摆也能正常工作（此时靠键盘 1~6 与 Tab）。
 */
UCLASS(Abstract)
class UILCombatCommandWidget : public UILUserWidgetBase
{
	GENERATED_BODY()

public:
	/** 指令下达事件；由战斗导演组件在开战时绑定。 */
	FILOnCombatCommandChosen OnCommandChosen;

	/** 技能发动事件；由战斗导演组件在开战时绑定。 */
	FILOnCombatSkillChosen OnSkillChosen;

	/** 更新状态行文本（当前回合、行动者、提示）。 */
	void SetStatusText(const FText& InText);

	/**
	 * 更新目标行文本。
	 * @param InText 已格式化好的完整文本；传空文本会显示「目标：无」
	 */
	void SetTargetText(const FText& InText);

	/** 显示终局结果文本（胜利 / 战败 / 撤退成功）。 */
	void ShowResult(const FText& InResultText);

	/** 隐藏结果文本（下一场战斗开始时调用）。 */
	void ClearResult();

	/**
	 * 设置指令是否可下达。
	 * @param bInEnabled false 时所有指令/技能按钮与目标切换全部置灰，键盘通道也会被忽略
	 */
	void SetCommandEnabled(bool bInEnabled);

	/**
	 * 刷新可选目标列表（两个数组按位置一一对应）。
	 * 列表为空时攻击按钮自动置灰。
	 */
	void SetSelectableTargets(const TArray<int32>& InTargetIndices, const TArray<FText>& InTargetLabels);

	/** 当前选中的目标索引；无可选目标时返回 INDEX_NONE。 */
	int32 GetCurrentTargetIndex() const;

	/**
	 * 刷新单个技能的可用状态与按钮文案。
	 * @param InSkill             技能类型（None 直接忽略）
	 * @param bReady              冷却是否结束
	 * @param InCooldownRemaining 剩余冷却回合数（>0 时按钮文案显示后缀）
	 */
	void SetSkillState(EILCombatSkill InSkill, bool bReady, int32 InCooldownRemaining);

	/**
	 * 下达一条指令。
	 * 键盘通道与外部（PlayerController 输入绑定）都走这里，因此不依赖控件是否获得焦点。
	 * @return 指令被接受并已广播时返回 true
	 */
	bool HandleCommandInput(EILCombatCommand InCommand);

	/**
	 * 发动一个战斗特技。
	 * 冷却未结束、未处于可操作状态、攻击类技能没有目标时都会被拒绝。
	 * @return 技能被接受并已广播时返回 true
	 */
	bool HandleSkillInput(EILCombatSkill InSkill);

	/**
	 * 循环切换目标。
	 * @param InDelta +1 下一个，-1 上一个；目标数不足 2 时忽略
	 */
	void CycleTarget(int32 InDelta);

protected:
	virtual void NativeConstruct() override;

	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	/** 攻击按钮点击。 */
	UFUNCTION()
	void OnAttackClicked();

	/** 防御按钮点击。 */
	UFUNCTION()
	void OnDefendClicked();

	/** 逃跑按钮点击。 */
	UFUNCTION()
	void OnFleeClicked();

	/** 上一个目标。 */
	UFUNCTION()
	void OnTargetPrevClicked();

	/** 下一个目标。 */
	UFUNCTION()
	void OnTargetNextClicked();

	/** 猛击按钮点击。 */
	UFUNCTION()
	void OnHeavyStrikeClicked();

	/** 精准一击按钮点击。 */
	UFUNCTION()
	void OnPreciseStrikeClicked();

	/** 格挡姿态按钮点击。 */
	UFUNCTION()
	void OnGuardStanceClicked();

	/** 状态行文本。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	/** 目标行文本。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TargetText;

	/** 终局结果文本。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ResultText;

	/** 攻击按钮。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> AttackButton;

	/** 防御按钮。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> DefendButton;

	/** 逃跑按钮。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> FleeButton;

	/** 切换上一目标。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> TargetPrevButton;

	/** 切换下一目标。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> TargetNextButton;

	/** 猛击按钮。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> HeavyStrikeButton;

	/** 精准一击按钮。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> PreciseStrikeButton;

	/** 格挡姿态按钮。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> GuardStanceButton;

	/** 猛击按钮内的文字（用于显示冷却后缀）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HeavyStrikeLabel;

	/** 精准一击按钮内的文字。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PreciseStrikeLabel;

	/** 格挡姿态按钮内的文字。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GuardStanceLabel;

private:
	/** 按当前游标刷新目标行显示。 */
	void RefreshTargetText();

	/** 取技能对应的按钮（未摆放时返回 nullptr）。 */
	UButton* GetSkillButton(EILCombatSkill InSkill) const;

	/** 取技能对应的按钮文字（未摆放时返回 nullptr）。 */
	UTextBlock* GetSkillLabel(EILCombatSkill InSkill) const;

	/** 按「允许行动 + 冷却结束」重算某个技能按钮的可用性。 */
	void RefreshSkillButton(EILCombatSkill InSkill);

	/** 技能的默认中文名（用于按钮文案）。 */
	static FString GetSkillDisplayName(EILCombatSkill InSkill);

	/** 指令当前是否可下达。 */
	bool bCommandEnabled = false;

	/** 各技能冷却是否已结束（未记录视为不可用，等外部首次推送）。 */
	TMap<EILCombatSkill, bool> SkillReadyFlags;

	/** 可选目标的阵营内索引。 */
	TArray<int32> TargetIndices;

	/** 可选目标的显示名，与 TargetIndices 一一对应。 */
	TArray<FText> TargetLabels;

	/** 当前目标在 TargetIndices 中的位置。 */
	int32 TargetCursor = 0;
};
