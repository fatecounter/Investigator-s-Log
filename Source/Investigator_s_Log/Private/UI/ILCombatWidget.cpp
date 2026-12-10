#include "UI/ILCombatWidget.h"
#include "UI/ILPortraitPanel.h"

#include "Blueprint/UserWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateColor.h"
#include "Subsystems/ILDialogueRunner.h"
#include "TimerManager.h"

namespace
{
	/** 飘字最长显示字符数（超出截断，避免整句日志糊在屏幕上）。 */
	constexpr int32 FloatingTextMaxLength = 16;

	/**
	 * 按日志类型给出统一的反馈配色。
	 * @param LogType 日志条目类型
	 * @return 用于行动大字与飘字的颜色
	 */
	FLinearColor ColorForLogType(EILCombatLogType InLogType)
	{
		switch (InLogType)
		{
		case EILCombatLogType::Damage:
			return FLinearColor(1.f, 0.93f, 0.72f);		// 暖白：造成伤害
		case EILCombatLogType::DodgeRoll:
			return FLinearColor(0.55f, 0.9f, 1.f);		// 青：闪避成功
		case EILCombatLogType::CriticalFail:
			return FLinearColor(1.f, 0.38f, 0.34f);		// 红：大失败自伤
		case EILCombatLogType::AttackRoll:
			return FLinearColor(0.72f, 0.72f, 0.76f);	// 灰：挥空未命中
		case EILCombatLogType::CombatEnd:
			return FLinearColor(1.f, 0.84f, 0.35f);		// 金：战斗终局
		default:
			return FLinearColor::White;
		}
	}

	/**
	 * 把整条日志压成适合飘字的短文本。
	 * 日志文案是给日志栏读的，直接飘出整句会遮住画面，故截断处理。
	 * @param Entry 战斗日志条目
	 * @return 截断后的短文本
	 */
	FText MakeFloatingText(const FILCombatLogEntry& Entry)
	{
		FString Text = Entry.Message.ToString();
		Text.ReplaceInline(TEXT("\n"), TEXT(" "));
		if (Text.Len() > FloatingTextMaxLength)
		{
			Text.LeftInline(FloatingTextMaxLength);
			Text.Append(TEXT("…"));
		}
		return FText::FromString(Text);
	}
}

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

	// 表现层状态复位（血条从满起跑，抖动与飘字清空）
	PlayerDisplayPercent = 1.f;
	PlayerTargetPercent = 1.f;
	EnemyDisplayPercent = 1.f;
	EnemyTargetPercent = 1.f;
	PlayerShakeTime = 0.f;
	EnemyShakeTime = 0.f;
	// 受击闪烁复位：计时清零并把头像颜色恢复白色
	PlayerVictimFlashTime = 0.f;
	EnemyVictimFlashTime = 0.f;
	if (PlayerAvatar)
	{
		PlayerAvatar->SetColorAndOpacity(FLinearColor::White);
	}
	if (EnemyAvatar)
	{
		EnemyAvatar->SetColorAndOpacity(FLinearColor::White);
	}
	// 立绘复位：清零计时与当前 ID，避免上一场残留
	PortraitShakeTime = 0.f;
	PortraitFadeTime = 0.f;
	PortraitFadeOutTime = 0.f;
	PortraitSwapPendingId = NAME_None;
	CurrentPortraitId = NAME_None;
	if (UWidget* PortraitVisual = GetPortraitVisual())
	{
		PortraitVisual->SetRenderTranslation(FVector2D::ZeroVector);
		PortraitVisual->SetRenderOpacity(0.f);
		PortraitVisual->SetVisibility(ESlateVisibility::Collapsed);
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (CombatLogText)
	{
		CombatLogText->SetText(FText::GetEmpty());
	}
	if (LatestActionText)
	{
		LatestActionText->SetText(FText::GetEmpty());
	}
	// 分栏日志复位：新一场战斗不继承上一场的残留文本
	PlayerLogAccumulated.Reset();
	EnemyLogAccumulated.Reset();
	if (PlayerLogText)
	{
		PlayerLogText->SetText(FText::GetEmpty());
	}
	if (EnemyLogText)
	{
		EnemyLogText->SetText(FText::GetEmpty());
	}

	// 分条血条只在「敌人 >1 且容器可用」时重建，其余情况沿用汇总血条
	const int32 EnemyCount = CachedLog[0].EnemyHPs.Num();
	RebuildEnemyBars(EnemyCount);
	if (EnemyHPBars.Num() > 0)
	{
		EnemyMaxHPs = CachedLog[0].EnemyHPs;
		EnemyBarDisplayPercents.Init(1.f, EnemyHPBars.Num());
		EnemyBarTargetPercents.Init(1.f, EnemyHPBars.Num());
	}
	if (EnemyNameText && EnemyHPBars.Num() > 0)
	{
		EnemyNameText->SetText(FText::FromString(FString::Printf(TEXT("敌方 ×%d"), EnemyHPBars.Num())));
	}

	// 我方分条血条：主角 + 参战队友（只有主角时沿用顶部汇总血条）
	const int32 AllyCount = CachedLog[0].AllyHPs.Num();
	RebuildAllyBars(AllyCount);
	if (AllyHPBars.Num() > 0)
	{
		AllyMaxHPs = CachedLog[0].AllyHPs;
		AllyBarDisplayPercents.Init(1.f, AllyHPBars.Num());
		AllyBarTargetPercents.Init(1.f, AllyHPBars.Num());
	}

	// 立即播放首条；后续节奏由 AdvanceEntry 按条目类型自行调度（支持命中定格）
	AdvanceEntry();
}

void UILCombatWidget::AdvanceEntry()
{
	if (CurrentEntryIndex >= CachedLog.Num())
	{
		return;
	}
	const FILCombatLogEntry& Entry = CachedLog[CurrentEntryIndex];
	++CurrentEntryIndex;

	// 目标百分比只记录，实际变化交给 NativeTick 插值（避免血条瞬跳）
	PlayerTargetPercent = FMath::Clamp(
		static_cast<float>(Entry.PlayerHPAfter) / static_cast<float>(FMath::Max(1, PlayerMaxHP)), 0.f, 1.f);
	EnemyTargetPercent = FMath::Clamp(
		static_cast<float>(Entry.EnemyHPAfter) / static_cast<float>(FMath::Max(1, EnemyInitialHP)), 0.f, 1.f);

	// 回合头只刷标题；其余条目追加滚动日志 + 刷新行动大字
	if (Entry.LogType == EILCombatLogType::TurnHeader)
	{
		if (CombatTitleText)
		{
			CombatTitleText->SetText(Entry.Message);
		}
	}
	else
	{
		// 日志按阵营分栏：玩家条目进玩家栏、敌人条目进敌方栏；
		// 分栏控件缺失或全局条目（如终局）退回统一日志框，保证信息不丢
		bool bLoggedToSide = false;
		if (Entry.ActingSide == EILCombatSide::Ally && PlayerLogText)
		{
			AppendSideLog(PlayerLogAccumulated, PlayerLogText, Entry.Message);
			bLoggedToSide = true;
		}
		else if (Entry.ActingSide == EILCombatSide::Enemy && EnemyLogText)
		{
			AppendSideLog(EnemyLogAccumulated, EnemyLogText, Entry.Message);
			bLoggedToSide = true;
		}
		if (!bLoggedToSide && CombatLogText)
		{
			if (!AccumulatedText.IsEmpty())
			{
				AccumulatedText.Append(TEXT("\n"));
			}
			AccumulatedText.Append(Entry.Message.ToString());
			CombatLogText->SetText(FText::FromString(AccumulatedText));
		}
		if (LatestActionText)
		{
			LatestActionText->SetText(Entry.Message);
			LatestActionText->SetColorAndOpacity(FSlateColor(GetLogColor(Entry.LogType)));
		}

		// 行动方立绘：本轮谁投骰子就浮现谁，并震动一下
		UpdateActorPortrait(Entry);

		// 阵营判断改用 ActingSide：队友同样是我方，不能再依赖「ActingUnitIndex == 0」
		const bool bPlayerActing = (Entry.ActingSide == EILCombatSide::Ally);
		switch (Entry.LogType)
		{
		case EILCombatLogType::Damage:
			// 玩家出手则敌方受击，敌人出手则我方受击
			if (bPlayerActing)
			{
				EnemyShakeTime = ShakeDuration;
				EnemyVictimFlashTime = VictimFlashDuration;
			}
			else
			{
				PlayerShakeTime = ShakeDuration;
				PlayerVictimFlashTime = VictimFlashDuration;
			}
			SpawnFloatingText(MakeFloatingText(Entry), GetLogColor(Entry.LogType), /*bEnemySide=*/bPlayerActing);
			break;

		case EILCombatLogType::DodgeRoll:
		case EILCombatLogType::AttackRoll:
			// 无功而返：抖动幅度减半，只做轻提示
			if (bPlayerActing)
			{
				EnemyShakeTime = ShakeDuration * 0.5f;
			}
			else
			{
				PlayerShakeTime = ShakeDuration * 0.5f;
			}
			SpawnFloatingText(MakeFloatingText(Entry), GetLogColor(Entry.LogType), /*bEnemySide=*/bPlayerActing);
			break;

		case EILCombatLogType::CriticalFail:
			// 大失败是自伤：抖动与闪烁都落在行动方自己身上，飘字也留在自己这一侧
			if (bPlayerActing)
			{
				PlayerShakeTime = ShakeDuration;
				PlayerVictimFlashTime = VictimFlashDuration;
			}
			else
			{
				EnemyShakeTime = ShakeDuration;
				EnemyVictimFlashTime = VictimFlashDuration;
			}
			SpawnFloatingText(MakeFloatingText(Entry), GetLogColor(Entry.LogType), /*bEnemySide=*/!bPlayerActing);
			break;

		default:
			break;
		}
	}

	// 分条血条按快照刷新目标值（单敌人/旧数据时内部直接跳过）
	ApplyEnemyHPSnapshot(Entry.EnemyHPs);
	ApplyAllyHPSnapshot(Entry.AllyHPs);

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
		return;
	}

	// 未播完：命中与大失败条额外停顿，制造「打中时画面顿一下」的打击感
	const float HitStop = (Entry.LogType == EILCombatLogType::Damage
		|| Entry.LogType == EILCombatLogType::CriticalFail) ? HitStopDuration : 0.f;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			EntryTimerHandle, this, &UILCombatWidget::AdvanceEntry, EntryPlayInterval + HitStop, false);
	}
}

void UILCombatWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 血条追赶目标值：插值速度由 BarInterpSpeed 控制（0 等价于瞬变）；
	// 我方拆成多条目血条时，顶部汇总条不再更新
	if (PlayerHPBar && AllyHPBars.Num() == 0)
	{
		PlayerDisplayPercent = FMath::FInterpTo(PlayerDisplayPercent, PlayerTargetPercent, InDeltaTime, BarInterpSpeed);
		PlayerHPBar->SetPercent(PlayerDisplayPercent);
	}

	// 我方分条血条（主角 + 队友）同样平滑追赶
	for (int32 Index = 0; Index < AllyHPBars.Num(); ++Index)
	{
		UProgressBar* Bar = AllyHPBars[Index].Get();
		if (Bar == nullptr
			|| !AllyBarDisplayPercents.IsValidIndex(Index)
			|| !AllyBarTargetPercents.IsValidIndex(Index))
		{
			continue;
		}
		AllyBarDisplayPercents[Index] = FMath::FInterpTo(
			AllyBarDisplayPercents[Index], AllyBarTargetPercents[Index], InDeltaTime, BarInterpSpeed);
		Bar->SetPercent(AllyBarDisplayPercents[Index]);
	}

	// 汇总敌方血条仅在「没有分条血条」时使用
	if (EnemyHPBar && EnemyHPBars.Num() == 0)
	{
		EnemyDisplayPercent = FMath::FInterpTo(EnemyDisplayPercent, EnemyTargetPercent, InDeltaTime, BarInterpSpeed);
		EnemyHPBar->SetPercent(EnemyDisplayPercent);
	}

	for (int32 Index = 0; Index < EnemyHPBars.Num(); ++Index)
	{
		UProgressBar* Bar = EnemyHPBars[Index].Get();
		if (Bar == nullptr
			|| !EnemyBarDisplayPercents.IsValidIndex(Index)
			|| !EnemyBarTargetPercents.IsValidIndex(Index))
		{
			continue;
		}
		EnemyBarDisplayPercents[Index] = FMath::FInterpTo(
			EnemyBarDisplayPercents[Index], EnemyBarTargetPercents[Index], InDeltaTime, BarInterpSpeed);
		Bar->SetPercent(EnemyBarDisplayPercents[Index]);
	}

	// 整卡抖动衰减 + 飘字上飘
	ApplyShake(PlayerCard.Get(), PlayerShakeTime, InDeltaTime);
	ApplyShake(EnemyCard.Get(), EnemyShakeTime, InDeltaTime);
	UpdateFloatingTexts(InDeltaTime);

	// 受击方颜色闪烁：从暖色衰减回白（强度低于行动方震动，保持视觉层级：行动方 > 受击方）
	auto UpdateVictimFlash = [this, InDeltaTime](UImage* Avatar, float& RemainingTime)
	{
		if (Avatar == nullptr || RemainingTime <= 0.f)
		{
			return;
		}
		RemainingTime = FMath::Max(0.f, RemainingTime - InDeltaTime);
		const float Ratio = (VictimFlashDuration > KINDA_SMALL_NUMBER)
			? (RemainingTime / VictimFlashDuration) : 0.f;
		Avatar->SetColorAndOpacity(FLinearColor::LerpUsingHSV(FLinearColor::White, VictimFlashColor, Ratio));
	};
	UpdateVictimFlash(PlayerAvatar.Get(), PlayerVictimFlashTime);
	UpdateVictimFlash(EnemyAvatar.Get(), EnemyVictimFlashTime);

	// 立绘：淡出 → 换图 → 淡入，加震动衰减（与卡片抖动分开计时，互不影响）
	// ActorPortraitPanel 存在时，显隐/位移/透明度统一作用在外层容器上
	if (UWidget* PortraitVisual = GetPortraitVisual())
	{
		// 切换角色时先淡出旧图，淡出结束再提交新图，避免硬切跳变
		if (PortraitFadeOutTime > 0.f)
		{
			PortraitFadeOutTime = FMath::Max(0.f, PortraitFadeOutTime - InDeltaTime);
			const float FadeOutRatio = FMath::Clamp(
				PortraitFadeOutTime / FMath::Max(0.01f, PortraitFadeOutDuration), 0.f, 1.f);
			PortraitVisual->SetRenderOpacity(FadeOutRatio);
			if (PortraitFadeOutTime <= 0.f && !PortraitSwapPendingId.IsNone())
			{
				const FName PendingId = PortraitSwapPendingId;
				PortraitSwapPendingId = NAME_None;
				CommitPortrait(PendingId, bPortraitSwapPendingAllySide);
			}
		}
		if (PortraitFadeTime > 0.f)
		{
			PortraitFadeTime = FMath::Max(0.f, PortraitFadeTime - InDeltaTime);
			const float FadeRatio = 1.f - FMath::Clamp(
				PortraitFadeTime / FMath::Max(0.01f, PortraitFadeInDuration), 0.f, 1.f);
			PortraitVisual->SetRenderOpacity(FadeRatio);
		}
		if (PortraitShakeTime > 0.f)
		{
			PortraitShakeTime = FMath::Max(0.f, PortraitShakeTime - InDeltaTime);
			if (PortraitShakeTime <= 0.f)
			{
				// 计时结束必须复位，否则立绘会停在被抖偏的位置
				PortraitVisual->SetRenderTranslation(FVector2D::ZeroVector);
			}
			else
			{
				const float Ratio = (PortraitShakeDuration > KINDA_SMALL_NUMBER)
					? (PortraitShakeTime / PortraitShakeDuration) : 0.f;
				const float OffsetX = FMath::Sin(PortraitShakeTime * 95.f) * PortraitShakeAmplitude * Ratio;
				// 贴底后只允许向上抖动，避免向下穿出画面底边
				const float OffsetY = -FMath::Abs(FMath::Cos(PortraitShakeTime * 120.f)) * PortraitShakeAmplitude * 0.35f * Ratio;
				PortraitVisual->SetRenderTranslation(FVector2D(OffsetX, OffsetY));
			}
		}
	}
}

void UILCombatWidget::HidePanel()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EntryTimerHandle);
	}
	// 清掉未播完的飘字，避免收起后残留在屏幕上
	for (FFloatingTextRuntime& Item : FloatingTexts)
	{
		if (UTextBlock* Text = Item.Text.Get())
		{
			Text->RemoveFromParent();
		}
	}
	FloatingTexts.Reset();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UILCombatWidget::NativeDestruct()
{
	// 析构兜底清表，防止 World 销毁后计时器与飘字控件悬挂
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EntryTimerHandle);
	}
	for (FFloatingTextRuntime& Item : FloatingTexts)
	{
		if (UTextBlock* Text = Item.Text.Get())
		{
			Text->RemoveFromParent();
		}
	}
	FloatingTexts.Reset();
	Super::NativeDestruct();
}

void UILCombatWidget::AppendSideLog(FString& Accumulated, UTextBlock* Target, const FText& Message)
{
	if (!Accumulated.IsEmpty())
	{
		Accumulated.Append(TEXT("\n"));
	}
	Accumulated.Append(Message.ToString());

	// 超出最大行数时裁掉最早的行，避免长战斗把面板顶爆
	const int32 MaxLines = FMath::Max(1, MaxSideLogLines);
	TArray<FString> Lines;
	Accumulated.ParseIntoArrayLines(Lines, true);
	if (Lines.Num() > MaxLines)
	{
		const int32 StartIndex = Lines.Num() - MaxLines;
		FString Trimmed;
		for (int32 Index = StartIndex; Index < Lines.Num(); ++Index)
		{
			if (!Trimmed.IsEmpty())
			{
				Trimmed.Append(TEXT("\n"));
			}
			Trimmed.Append(Lines[Index]);
		}
		Accumulated = MoveTemp(Trimmed);
	}

	if (Target)
	{
		Target->SetText(FText::FromString(Accumulated));
	}
}

FLinearColor UILCombatWidget::GetLogColor(EILCombatLogType InLogType) const
{
	return ColorForLogType(InLogType);
}

void UILCombatWidget::RebuildEnemyBars(int32 EnemyCount)
{
	EnemyHPBars.Reset();
	EnemyMaxHPs.Reset();
	EnemyBarDisplayPercents.Reset();
	EnemyBarTargetPercents.Reset();

	if (EnemyHPRow == nullptr)
	{
		return;
	}
	// 每场战斗重新生成，避免上一场的敌人数残留
	EnemyHPRow->ClearChildren();
	if (EnemyCount <= 1)
	{
		return;
	}

	for (int32 Index = 0; Index < EnemyCount; ++Index)
	{
		UProgressBar* Bar = NewObject<UProgressBar>(this);
		if (Bar == nullptr)
		{
			continue;
		}
		Bar->SetPercent(1.f);
		Bar->SetFillColorAndOpacity(FLinearColor(0.85f, 0.28f, 0.28f));
		EnemyHPRow->AddChild(Bar);
		EnemyHPBars.Add(Bar);
	}
}

void UILCombatWidget::ApplyEnemyHPSnapshot(const TArray<int32>& EnemyHPs)
{
	if (EnemyHPBars.Num() == 0 || EnemyHPs.Num() == 0)
	{
		return;
	}

	int32 AliveCount = 0;
	for (const int32 HP : EnemyHPs)
	{
		if (HP > 0)
		{
			++AliveCount;
		}
	}

	const int32 Count = FMath::Min(EnemyHPBars.Num(), EnemyHPs.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 MaxHP = FMath::Max(1, EnemyMaxHPs.IsValidIndex(Index) ? EnemyMaxHPs[Index] : 1);
		const float Target = FMath::Clamp(static_cast<float>(EnemyHPs[Index]) / static_cast<float>(MaxHP), 0.f, 1.f);
		if (EnemyBarTargetPercents.IsValidIndex(Index))
		{
			EnemyBarTargetPercents[Index] = Target;
		}

		// 倒下的敌人血条压暗，存活数一眼可辨
		if (UProgressBar* Bar = EnemyHPBars[Index].Get())
		{
			Bar->SetFillColorAndOpacity(EnemyHPs[Index] > 0
				? FLinearColor(0.85f, 0.28f, 0.28f)
				: FLinearColor(0.26f, 0.26f, 0.3f));
		}
	}

	if (EnemyNameText)
	{
		EnemyNameText->SetText(FText::FromString(FString::Printf(TEXT("敌方 ×%d"), AliveCount)));
	}
}

void UILCombatWidget::RebuildAllyBars(int32 AllyCount)
{
	AllyHPBars.Reset();
	AllyMaxHPs.Reset();
	AllyBarDisplayPercents.Reset();
	AllyBarTargetPercents.Reset();

	if (PlayerHPRow == nullptr)
	{
		return;
	}
	// 每场战斗重新生成，避免上一场的人数残留
	PlayerHPRow->ClearChildren();
	if (AllyCount <= 1)
	{
		// 只有主角时不拆条，继续用顶部汇总血条
		return;
	}

	for (int32 Index = 0; Index < AllyCount; ++Index)
	{
		UProgressBar* Bar = NewObject<UProgressBar>(this);
		if (Bar == nullptr)
		{
			continue;
		}
		Bar->SetPercent(1.f);
		// 主角用绿、队友用蓝，一眼区分是谁在挨打
		Bar->SetFillColorAndOpacity(Index == 0
			? FLinearColor(0.32f, 0.78f, 0.42f)
			: FLinearColor(0.38f, 0.62f, 0.85f));
		PlayerHPRow->AddChild(Bar);
		AllyHPBars.Add(Bar);
	}
}

void UILCombatWidget::ApplyAllyHPSnapshot(const TArray<int32>& AllyHPs)
{
	if (AllyHPBars.Num() == 0 || AllyHPs.Num() == 0)
	{
		return;
	}

	const int32 Count = FMath::Min(AllyHPBars.Num(), AllyHPs.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 MaxHP = FMath::Max(1, AllyMaxHPs.IsValidIndex(Index) ? AllyMaxHPs[Index] : 1);
		const float Target = FMath::Clamp(static_cast<float>(AllyHPs[Index]) / static_cast<float>(MaxHP), 0.f, 1.f);
		if (AllyBarTargetPercents.IsValidIndex(Index))
		{
			AllyBarTargetPercents[Index] = Target;
		}

		// 倒下的队友血条压暗；主角条不压暗（避免与「阵亡」混淆）
		if (Index > 0 && AllyHPs[Index] <= 0)
		{
			if (UProgressBar* Bar = AllyHPBars[Index].Get())
			{
				Bar->SetFillColorAndOpacity(FLinearColor(0.26f, 0.26f, 0.3f));
			}
		}
	}
}

void UILCombatWidget::UpdateActorPortrait(const FILCombatLogEntry& Entry)
{
	if (!HasUsablePortrait())
	{
		return;
	}

	// 回合头/终局等全局条目不显示立绘，避免残留上一个人的图
	if (Entry.ActingUnitId.IsNone())
	{
		if (UWidget* PortraitVisual = GetPortraitVisual())
		{
			PortraitVisual->SetVisibility(ESlateVisibility::Collapsed);
		}
		CurrentPortraitId = NAME_None;
		PortraitSwapPendingId = NAME_None;
		PortraitFadeOutTime = 0.f;
		return;
	}

	const bool bIsAllySide = (Entry.ActingSide == EILCombatSide::Ally);

	// 换人且当前正显示着别人的图 → 先淡出，淡出结束后在 NativeTick 里提交换图
	const bool bDifferentActor = !CurrentPortraitId.IsNone() && CurrentPortraitId != Entry.ActingUnitId;
	const UWidget* PortraitVisual = GetPortraitVisual();
	if (bDifferentActor && PortraitVisual != nullptr && PortraitVisual->GetVisibility() != ESlateVisibility::Collapsed)
	{
		PortraitSwapPendingId = Entry.ActingUnitId;
		bPortraitSwapPendingAllySide = bIsAllySide;
		PortraitFadeOutTime = PortraitFadeOutDuration;
		return;
	}

	// 同一角色连续行动、或当前没有图：直接换图（同人时靠重新淡入 + 震动制造节奏）
	PortraitSwapPendingId = NAME_None;
	PortraitFadeOutTime = 0.f;
	CommitPortrait(Entry.ActingUnitId, bIsAllySide);
}

void UILCombatWidget::CommitPortrait(FName UnitId, bool bIsAllySide)
{
	if (!HasUsablePortrait())
	{
		return;
	}

	UTexture2D* Texture = FindPortraitTexture(UnitId);
	if (Texture == nullptr)
	{
		// 缺图时容器与本层图片都要收掉，避免残留上一人的图
		if (ActorPortraitPanel != nullptr && ActorPortraitPanel->HasPortraitImage())
		{
			ActorPortraitPanel->SetPortraitTexture(nullptr);
		}
		if (UWidget* PortraitVisual = GetPortraitVisual())
		{
			PortraitVisual->SetVisibility(ESlateVisibility::Collapsed);
		}
		CurrentPortraitId = NAME_None;
		return;
	}

	// 设图：容器存在时交给容器内部图片，否则设到本层 Image
	if (ActorPortraitPanel != nullptr && ActorPortraitPanel->HasPortraitImage())
	{
		ActorPortraitPanel->SetPortraitTexture(Texture);
	}
	else if (ActorPortrait != nullptr)
	{
		ActorPortrait->SetBrushFromTexture(Texture, /*bMatchSize=*/true);
		ActorPortrait->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	CurrentPortraitId = UnitId;

	// 定位作用在视觉主体上：有容器用容器，否则用本层图片
	UWidget* AnchorWidget = nullptr;
	if (ActorPortraitPanel != nullptr && ActorPortraitPanel->HasPortraitImage())
	{
		AnchorWidget = ActorPortraitPanel.Get();
	}
	else if (ActorPortrait != nullptr)
	{
		AnchorWidget = ActorPortrait.Get();
	}

	// 按阵营分侧：我方靠左、敌方靠右；Slot 不是 CanvasSlot 时静默跳过（布局交给 WBP）
	if (AnchorWidget != nullptr)
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(AnchorWidget->Slot))
		{
			// 优先用父面板的实际尺寸；尚未布局时用保守兜底尺寸
			FVector2D ParentSize(1920.f, 1080.f);
			if (const UPanelWidget* ParentPanel = AnchorWidget->GetParent())
			{
				const FVector2D CachedSize = ParentPanel->GetCachedGeometry().GetLocalSize();
				if (CachedSize.X > 0.f && CachedSize.Y > 0.f)
				{
					ParentSize = CachedSize;
				}
			}
			const float AnchorRatio = bIsAllySide ? PortraitAllyAnchorRatio : PortraitEnemyAnchorRatio;
			// 底边对齐：Alignment.Y = 1 让控件底边落在 Position.Y 上，从而紧贴画面底部
			CanvasSlot->SetAlignment(FVector2D(0.5f, 1.f));
			CanvasSlot->SetPosition(FVector2D(ParentSize.X * AnchorRatio, ParentSize.Y - PortraitBottomMargin));
		}
	}

	// 同一角色连续行动也重新震一下，强化「这一轮是谁在掷骰」的感知
	PortraitShakeTime = PortraitShakeDuration;
	PortraitFadeTime = PortraitFadeInDuration;
	if (UWidget* PortraitVisual = GetPortraitVisual())
	{
		PortraitVisual->SetRenderOpacity(0.f);
	}
}

UWidget* UILCombatWidget::GetPortraitVisual() const
{
	// 容器优先：容器内部自带图片，位移/透明度作用在整块上才不会只动一半
	if (ActorPortraitPanel != nullptr && ActorPortraitPanel->HasPortraitImage())
	{
		return ActorPortraitPanel;
	}
	return ActorPortrait;
}

bool UILCombatWidget::HasUsablePortrait() const
{
	// 容器内有图，或本层直接放了 Image，两者任一即可渲染立绘
	return (ActorPortraitPanel != nullptr && ActorPortraitPanel->HasPortraitImage()) || ActorPortrait != nullptr;
}

UTexture2D* UILCombatWidget::FindPortraitTexture(FName UnitId)
{
	if (UnitId.IsNone())
	{
		return nullptr;
	}

	// 先查缓存：一场战斗里同一角色会多次行动，避免重复加载
	if (const TObjectPtr<UTexture2D>* Cached = PortraitCache.Find(UnitId))
	{
		return Cached->Get();
	}

	// 约定路径：{目录}/{UnitId}.{UnitId}，与 Content 里资源命名保持一致
	const FString AssetPath = FString::Printf(TEXT("%s/%s.%s"),
		*PortraitTextureFolder, *UnitId.ToString(), *UnitId.ToString());
	UTexture2D* Loaded = LoadObject<UTexture2D>(nullptr, *AssetPath);
	if (Loaded == nullptr)
	{
		// 缺图只提示一次，不影响战斗推进
		UE_LOG(LogTemp, Warning, TEXT("[IL战斗] 立绘缺失: %s（约定路径 %s）"), *UnitId.ToString(), *AssetPath);
		return nullptr;
	}

	// 透明通道自检：无 alpha 时多表现为黑底/棋盘格，通常是导入压缩设置问题
	if (!Loaded->HasAlphaChannel() && !PortraitWarnedIds.Contains(UnitId))
	{
		PortraitWarnedIds.Add(UnitId);
		UE_LOG(LogTemp, Warning,
			TEXT("[IL战斗] 立绘无 Alpha 通道（建议 Compression Settings = UserInterface2D (RGBA)）: %s"),
			*UnitId.ToString());
	}

	PortraitCache.Add(UnitId, Loaded);
	return Loaded;
}

void UILCombatWidget::SpawnFloatingText(const FText& InText, const FLinearColor& InColor, bool bEnemySide)
{
	if (FloatLayer == nullptr)
	{
		return;
	}

	UTextBlock* Text = NewObject<UTextBlock>(this);
	if (Text == nullptr)
	{
		return;
	}
	Text->SetText(InText);
	Text->SetColorAndOpacity(FSlateColor(InColor));
	// 动态创建的控件没有 WBP 里的默认字体，显式指定核心字体保证可见
	Text->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 28));

	UCanvasPanelSlot* CanvasSlot = FloatLayer->AddChildToCanvas(Text);
	if (CanvasSlot == nullptr)
	{
		Text->RemoveFromParent();
		return;
	}
	CanvasSlot->SetAutoSize(true);
	CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));

	// 生成位置取容器尺寸比例：左侧我方、右侧敌方，纵向偏上。容器未布局时给保守兜底尺寸
	const FVector2D LayerSize = FloatLayer->GetCachedGeometry().GetLocalSize();
	const float BaseX = (LayerSize.X > 0.f ? LayerSize.X : 800.f) * (bEnemySide ? 0.72f : 0.28f);
	const float BaseY = (LayerSize.Y > 0.f ? LayerSize.Y : 400.f) * 0.45f;
	const FVector2D StartPos(
		BaseX + FMath::FRandRange(-28.f, 28.f),
		BaseY + FMath::FRandRange(-12.f, 12.f));
	CanvasSlot->SetPosition(StartPos);

	FFloatingTextRuntime Runtime;
	Runtime.Text = Text;
	Runtime.StartPos = StartPos;
	Runtime.Remaining = FloatingTextLife;
	// 飘字向各自外侧漂移，避免多条叠在一条竖线上
	Runtime.DriftDir = bEnemySide ? -1.f : 1.f;
	FloatingTexts.Add(Runtime);
}

void UILCombatWidget::UpdateFloatingTexts(float InDeltaTime)
{
	for (int32 Index = FloatingTexts.Num() - 1; Index >= 0; --Index)
	{
		FFloatingTextRuntime& Item = FloatingTexts[Index];
		UTextBlock* Text = Item.Text.Get();
		if (Text == nullptr)
		{
			FloatingTexts.RemoveAt(Index);
			continue;
		}

		Item.Remaining -= InDeltaTime;
		if (Item.Remaining <= 0.f)
		{
			Text->RemoveFromParent();
			FloatingTexts.RemoveAt(Index);
			continue;
		}

		// 进度 0→1：位置上飘 + 横向漂移；透明度前 50% 保持全亮，后 50% 才渐隐
		const float Progress = 1.f - FMath::Clamp(Item.Remaining / FMath::Max(0.01f, FloatingTextLife), 0.f, 1.f);
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Text->Slot))
		{
			CanvasSlot->SetPosition(Item.StartPos
				+ FVector2D(Item.DriftDir * 30.f * Progress, -FloatingTextRise * Progress));
		}
		// 前 15% 从 1.8 倍快速缩回 1.0，制造数字「蹦出来」的力道感
		constexpr float PunchEndRatio = 0.15f;
		constexpr float PunchStartScale = 1.8f;
		const float PunchAlpha = FMath::Clamp(Progress / PunchEndRatio, 0.f, 1.f);
		const float PunchScale = FMath::InterpEaseOut(PunchStartScale, 1.f, PunchAlpha, 2.f);
		FWidgetTransform PunchTransform;
		PunchTransform.Scale = FVector2D(PunchScale, PunchScale);
		Text->SetRenderTransform(PunchTransform);

		constexpr float FadeStart = 0.5f;
		Text->SetRenderOpacity(1.f - FMath::Clamp((Progress - FadeStart) / (1.f - FadeStart), 0.f, 1.f));
	}
}

void UILCombatWidget::ApplyShake(UWidget* Card, float& RemainingTime, float InDeltaTime)
{
	if (Card == nullptr || RemainingTime <= 0.f)
	{
		return;
	}

	RemainingTime = FMath::Max(0.f, RemainingTime - InDeltaTime);
	if (RemainingTime <= 0.f)
	{
		// 计时结束必须复位，否则卡片会停在被抖偏的位置
		Card->SetRenderTranslation(FVector2D::ZeroVector);
		return;
	}

	// 高频正弦 × 线性衰减：X/Y 双轴错频，撞击感更蛮且自然收束
	const float Ratio = (ShakeDuration > KINDA_SMALL_NUMBER) ? (RemainingTime / ShakeDuration) : 0.f;
	const float OffsetX = FMath::Sin(RemainingTime * 90.f) * ShakeAmplitude * Ratio;
	const float OffsetY = FMath::Cos(RemainingTime * 115.f) * ShakeAmplitude * 0.45f * Ratio;
	Card->SetRenderTranslation(FVector2D(OffsetX, OffsetY));
}