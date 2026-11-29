#include "UI/ILCombatWidget.h"

#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Subsystems/ILDialogueRunner.h"
#include "TimerManager.h"
#include "Types/SlateEnums.h"

void UILCombatWidget::PlayCombat(UILDialogueRunner* InRunner)
{
	// 空防御：运行器无效或无待决战斗时绝不播放（假成功教训：所有分支有出口）
	if (InRunner == nullptr || !InRunner->IsCombatPending())
	{
		UE_LOG(LogTemp, Warning, TEXT("[IL战斗面板] PlayCombat 被调用但无待决战斗，忽略"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	RunnerPtr = InRunner;
	CachedLog = InRunner->GetPendingCombatLog();
	if (CachedLog.Num() == 0)
	{
		// 空日志兜底：直接交还推进权，防止面板卡死在空白状态
		InRunner->ResolveCombat();
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 首条为回合头快照：血条分母由此确定
	PlayerMaxHP = FMath::Max(1, CachedLog[0].PlayerHPAfter);
	EnemyInitialHP = FMath::Max(1, CachedLog[0].EnemyHPAfter);
	CurrentEntryIndex = 0;
	AccumulatedText.Reset();

	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (CombatLogText)
	{
		CombatLogText->SetText(FText::GetEmpty());
	}

	// 立即播放首条，随后按间隔循环推进
	AdvanceEntry();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			EntryTimerHandle, this, &UILCombatWidget::AdvanceEntry, EntryPlayInterval, true);
	}
}

void UILCombatWidget::AdvanceEntry()
{
	if (CurrentEntryIndex >= CachedLog.Num())
	{
		return;
	}
	const FILCombatLogEntry& Entry = CachedLog[CurrentEntryIndex];
	++CurrentEntryIndex;

	// 回合头只刷标题；其余条目追加到滚动日志
	if (CombatTitleText && Entry.LogType == EILCombatLogType::TurnHeader)
	{
		CombatTitleText->SetText(Entry.Message);
	}
	if (CombatLogText && Entry.LogType != EILCombatLogType::TurnHeader)
	{
		if (!AccumulatedText.IsEmpty())
		{
			AccumulatedText.Append(TEXT("\n"));
		}
		AccumulatedText.Append(Entry.Message.ToString());
		CombatLogText->SetText(FText::FromString(AccumulatedText));
	}

	// 双血条按快照刷新（敌方为存活之和 / 初始之和）
	if (PlayerHPBar)
	{
		PlayerHPBar->SetPercent(static_cast<float>(Entry.PlayerHPAfter) / static_cast<float>(PlayerMaxHP));
	}
	if (EnemyHPBar)
	{
		EnemyHPBar->SetPercent(static_cast<float>(Entry.EnemyHPAfter) / static_cast<float>(EnemyInitialHP));
	}

	// 播完终局条目：停表 → 交还推进权（回写 HP → 广播 → 进胜负节点）
	if (CurrentEntryIndex >= CachedLog.Num())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(EntryTimerHandle);
		}
		SetVisibility(ESlateVisibility::Collapsed);
		if (UILDialogueRunner* Runner = RunnerPtr.Get())
		{
			Runner->ResolveCombat();
		}
	}
}

void UILCombatWidget::HidePanel()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EntryTimerHandle);
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

void UILCombatWidget::NativeDestruct()
{
	// 析构兜底清表，防止 World 销毁后计时器悬挂
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EntryTimerHandle);
	}
	Super::NativeDestruct();
}
