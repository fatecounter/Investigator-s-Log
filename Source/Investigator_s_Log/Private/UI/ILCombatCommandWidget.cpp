#include "UI/ILCombatCommandWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"

void UILCombatCommandWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 键盘通道需要控件可聚焦；同时保留 HandleCommandInput / HandleSkillInput 供外部输入绑定直接调用，
	// 因此即使控件没拿到焦点（例如 UI 输入模式为 GameAndUI）也不会丢失操作能力
	SetIsFocusable(true);

	if (AttackButton)
	{
		AttackButton->OnClicked.AddDynamic(this, &UILCombatCommandWidget::OnAttackClicked);
	}
	if (DefendButton)
	{
		DefendButton->OnClicked.AddDynamic(this, &UILCombatCommandWidget::OnDefendClicked);
	}
	if (FleeButton)
	{
		FleeButton->OnClicked.AddDynamic(this, &UILCombatCommandWidget::OnFleeClicked);
	}
	if (TargetPrevButton)
	{
		TargetPrevButton->OnClicked.AddDynamic(this, &UILCombatCommandWidget::OnTargetPrevClicked);
	}
	if (TargetNextButton)
	{
		TargetNextButton->OnClicked.AddDynamic(this, &UILCombatCommandWidget::OnTargetNextClicked);
	}
	if (HeavyStrikeButton)
	{
		HeavyStrikeButton->OnClicked.AddDynamic(this, &UILCombatCommandWidget::OnHeavyStrikeClicked);
	}
	if (PreciseStrikeButton)
	{
		PreciseStrikeButton->OnClicked.AddDynamic(this, &UILCombatCommandWidget::OnPreciseStrikeClicked);
	}
	if (GuardStanceButton)
	{
		GuardStanceButton->OnClicked.AddDynamic(this, &UILCombatCommandWidget::OnGuardStanceClicked);
	}

	// 初始态：无目标、不可操作，技能等外部首次推送状态
	RefreshTargetText();
	SetCommandEnabled(false);
	RefreshSkillButton(EILCombatSkill::HeavyStrike);
	RefreshSkillButton(EILCombatSkill::PreciseStrike);
	RefreshSkillButton(EILCombatSkill::GuardStance);
	ClearResult();
}

void UILCombatCommandWidget::SetStatusText(const FText& InText)
{
	if (StatusText)
	{
		StatusText->SetText(InText);
	}
}

void UILCombatCommandWidget::SetTargetText(const FText& InText)
{
	if (TargetText == nullptr)
	{
		return;
	}

	// 外部给空文本时统一显示「无目标」，避免界面上出现半句残缺提示
	TargetText->SetText(InText.IsEmpty() ? FText::FromString(TEXT("目标：无")) : InText);
}

void UILCombatCommandWidget::ShowResult(const FText& InResultText)
{
	if (ResultText == nullptr)
	{
		return;
	}

	ResultText->SetText(InResultText);
	ResultText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UILCombatCommandWidget::ClearResult()
{
	if (ResultText == nullptr)
	{
		return;
	}

	ResultText->SetText(FText::GetEmpty());
	ResultText->SetVisibility(ESlateVisibility::Collapsed);
}

void UILCombatCommandWidget::SetCommandEnabled(bool bInEnabled)
{
	bCommandEnabled = bInEnabled;

	const bool bHasTarget = TargetIndices.Num() > 0;
	const bool bHasMultipleTargets = TargetIndices.Num() > 1;

	if (AttackButton)
	{
		// 攻击必须有目标，没有可选敌人时即使允许行动也点不动
		AttackButton->SetIsEnabled(bInEnabled && bHasTarget);
	}
	if (DefendButton)
	{
		DefendButton->SetIsEnabled(bInEnabled);
	}
	if (FleeButton)
	{
		FleeButton->SetIsEnabled(bInEnabled);
	}
	if (TargetPrevButton)
	{
		TargetPrevButton->SetIsEnabled(bInEnabled && bHasMultipleTargets);
	}
	if (TargetNextButton)
	{
		TargetNextButton->SetIsEnabled(bInEnabled && bHasMultipleTargets);
	}

	// 技能按钮还额外受冷却约束，交给统一的刷新函数判断
	RefreshSkillButton(EILCombatSkill::HeavyStrike);
	RefreshSkillButton(EILCombatSkill::PreciseStrike);
	RefreshSkillButton(EILCombatSkill::GuardStance);
}

void UILCombatCommandWidget::SetSelectableTargets(const TArray<int32>& InTargetIndices, const TArray<FText>& InTargetLabels)
{
	TargetIndices = InTargetIndices;
	TargetLabels = InTargetLabels;

	if (TargetIndices.Num() > 0)
	{
		// 目标列表刷新后保持原游标不越界（敌人倒下时列表会缩短）
		TargetCursor = FMath::Clamp(TargetCursor, 0, TargetIndices.Num() - 1);
	}
	else
	{
		TargetCursor = 0;
	}

	RefreshTargetText();

	// 目标集合变化会影响攻击按钮可用性，这里按当前开关状态重算一次
	SetCommandEnabled(bCommandEnabled);
}

int32 UILCombatCommandWidget::GetCurrentTargetIndex() const
{
	return TargetIndices.IsValidIndex(TargetCursor) ? TargetIndices[TargetCursor] : INDEX_NONE;
}

void UILCombatCommandWidget::SetSkillState(EILCombatSkill InSkill, bool bReady, int32 InCooldownRemaining)
{
	if (InSkill == EILCombatSkill::None)
	{
		return;
	}

	SkillReadyFlags.Add(InSkill, bReady);
	RefreshSkillButton(InSkill);

	// 冷却中把剩余回合写进按钮文字，玩家不必读日志也知道还要等几回合
	if (UTextBlock* SkillLabel = GetSkillLabel(InSkill))
	{
		const FString SkillName = GetSkillDisplayName(InSkill);
		SkillLabel->SetText(InCooldownRemaining > 0
			? FText::FromString(FString::Printf(TEXT("%s(%d)"), *SkillName, InCooldownRemaining))
			: FText::FromString(SkillName));
	}
}

bool UILCombatCommandWidget::HandleCommandInput(EILCombatCommand InCommand)
{
	if (!bCommandEnabled)
	{
		return false;
	}

	// 攻击必须锁定一个存活目标；防御与逃跑不需要目标
	if (InCommand == EILCombatCommand::Attack && GetCurrentTargetIndex() == INDEX_NONE)
	{
		return false;
	}

	const int32 TargetIndex = (InCommand == EILCombatCommand::Attack) ? GetCurrentTargetIndex() : INDEX_NONE;
	OnCommandChosen.ExecuteIfBound(InCommand, TargetIndex);
	return true;
}

bool UILCombatCommandWidget::HandleSkillInput(EILCombatSkill InSkill)
{
	if (!bCommandEnabled || InSkill == EILCombatSkill::None)
	{
		return false;
	}

	// 冷却未结束就不响应，避免玩家以为按了没反应——按钮此时也是灰的
	if (!SkillReadyFlags.FindRef(InSkill))
	{
		return false;
	}

	// 攻击类技能必须有目标；格挡姿态不需要目标
	const bool bNeedsTarget = (InSkill != EILCombatSkill::GuardStance);
	const int32 TargetIndex = bNeedsTarget ? GetCurrentTargetIndex() : INDEX_NONE;
	if (bNeedsTarget && TargetIndex == INDEX_NONE)
	{
		return false;
	}

	OnSkillChosen.ExecuteIfBound(InSkill, TargetIndex);
	return true;
}

void UILCombatCommandWidget::CycleTarget(int32 InDelta)
{
	if (TargetIndices.Num() <= 1 || InDelta == 0)
	{
		return;
	}

	// 先加目标总数再取模，保证负方向切换也能得到合法索引
	TargetCursor = (TargetCursor + InDelta + TargetIndices.Num()) % TargetIndices.Num();
	RefreshTargetText();
}

FReply UILCombatCommandWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey PressedKey = InKeyEvent.GetKey();

	// 数字键同时兼容主键盘与小键盘，方便不同使用习惯
	if (PressedKey == EKeys::One || PressedKey == EKeys::NumPadOne)
	{
		if (HandleCommandInput(EILCombatCommand::Attack))
		{
			return FReply::Handled();
		}
	}
	else if (PressedKey == EKeys::Two || PressedKey == EKeys::NumPadTwo)
	{
		if (HandleCommandInput(EILCombatCommand::Defend))
		{
			return FReply::Handled();
		}
	}
	else if (PressedKey == EKeys::Three || PressedKey == EKeys::NumPadThree)
	{
		if (HandleCommandInput(EILCombatCommand::Flee))
		{
			return FReply::Handled();
		}
	}
	else if (PressedKey == EKeys::Four || PressedKey == EKeys::NumPadFour)
	{
		if (HandleSkillInput(EILCombatSkill::HeavyStrike))
		{
			return FReply::Handled();
		}
	}
	else if (PressedKey == EKeys::Five || PressedKey == EKeys::NumPadFive)
	{
		if (HandleSkillInput(EILCombatSkill::PreciseStrike))
		{
			return FReply::Handled();
		}
	}
	else if (PressedKey == EKeys::Six || PressedKey == EKeys::NumPadSix)
	{
		if (HandleSkillInput(EILCombatSkill::GuardStance))
		{
			return FReply::Handled();
		}
	}
	else if (PressedKey == EKeys::Tab)
	{
		CycleTarget(1);
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UILCombatCommandWidget::RefreshTargetText()
{
	if (TargetText == nullptr)
	{
		return;
	}

	if (!TargetIndices.IsValidIndex(TargetCursor) || !TargetLabels.IsValidIndex(TargetCursor))
	{
		TargetText->SetText(FText::FromString(TEXT("目标：无")));
		return;
	}

	TargetText->SetText(FText::FromString(
		FString::Printf(TEXT("目标：%s"), *TargetLabels[TargetCursor].ToString())));
}

UButton* UILCombatCommandWidget::GetSkillButton(EILCombatSkill InSkill) const
{
	switch (InSkill)
	{
	case EILCombatSkill::HeavyStrike:
		return HeavyStrikeButton.Get();
	case EILCombatSkill::PreciseStrike:
		return PreciseStrikeButton.Get();
	case EILCombatSkill::GuardStance:
		return GuardStanceButton.Get();
	default:
		return nullptr;
	}
}

UTextBlock* UILCombatCommandWidget::GetSkillLabel(EILCombatSkill InSkill) const
{
	switch (InSkill)
	{
	case EILCombatSkill::HeavyStrike:
		return HeavyStrikeLabel.Get();
	case EILCombatSkill::PreciseStrike:
		return PreciseStrikeLabel.Get();
	case EILCombatSkill::GuardStance:
		return GuardStanceLabel.Get();
	default:
		return nullptr;
	}
}

void UILCombatCommandWidget::RefreshSkillButton(EILCombatSkill InSkill)
{
	if (UButton* SkillButton = GetSkillButton(InSkill))
	{
		// 未推送过状态的技能视为不可用，避免界面先亮起来再被置灰
		SkillButton->SetIsEnabled(bCommandEnabled && SkillReadyFlags.FindRef(InSkill));
	}
}

FString UILCombatCommandWidget::GetSkillDisplayName(EILCombatSkill InSkill)
{
	switch (InSkill)
	{
	case EILCombatSkill::HeavyStrike:
		return TEXT("猛击");
	case EILCombatSkill::PreciseStrike:
		return TEXT("精准一击");
	case EILCombatSkill::GuardStance:
		return TEXT("格挡姿态");
	default:
		return TEXT("技能");
	}
}

void UILCombatCommandWidget::OnAttackClicked()
{
	HandleCommandInput(EILCombatCommand::Attack);
}

void UILCombatCommandWidget::OnDefendClicked()
{
	HandleCommandInput(EILCombatCommand::Defend);
}

void UILCombatCommandWidget::OnFleeClicked()
{
	HandleCommandInput(EILCombatCommand::Flee);
}

void UILCombatCommandWidget::OnTargetPrevClicked()
{
	CycleTarget(-1);
}

void UILCombatCommandWidget::OnTargetNextClicked()
{
	CycleTarget(1);
}

void UILCombatCommandWidget::OnHeavyStrikeClicked()
{
	HandleSkillInput(EILCombatSkill::HeavyStrike);
}

void UILCombatCommandWidget::OnPreciseStrikeClicked()
{
	HandleSkillInput(EILCombatSkill::PreciseStrike);
}

void UILCombatCommandWidget::OnGuardStanceClicked()
{
	HandleSkillInput(EILCombatSkill::GuardStance);
}
