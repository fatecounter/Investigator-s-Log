#pragma once

#include "CoreMinimal.h"
#include "Core/ILCombatTypes.h"
#include "UI/ILUserWidgetBase.h"
#include "ILCombatWidget.generated.h"

class UCanvasPanel;
class UILDialogueRunner;
class UImage;
class UPanelWidget;
class UProgressBar;
class UTextBlock;
class UWidget;

/**
 * 战斗回放面板：逐条播放自动结算出的战斗日志（约 EntryPlayInterval 秒/条），
 * 同步刷新我方/敌方血条；播完把推进权交还运行器 ResolveCombat()
 * （回写 HP → 广播 → 进入胜利/失败节点），与骰子面板 PlayRoll→ResolveRoll 完全对称。
 *
 * 表现层（A+B 档）控件全部为 BindWidgetOptional：WBP 中未放置时自动退化为原始纯文本回放，
 * 战斗推进契约（ResolveCombat）不受影响；逐条敌人血条依赖日志条目的 EnemyHPs 快照。
 */
UCLASS(Abstract)
class UILCombatWidget : public UILUserWidgetBase
{
	GENERATED_BODY()

public:
	/**
	 * 弹出战斗面板并开始逐条回放。
	 * @param InRunner 对话运行器（弱引用；日志拉取与播完回调 ResolveCombat）
	 */
	void PlayCombat(UILDialogueRunner* InRunner);

	/** 收起面板并取消未触发的计时（与 PlayCombat 成对收尾）。 */
	void HidePanel();

protected:
	virtual void NativeDestruct() override;

	/**
	 * 逐帧推进表现层：血条平滑插值、整卡抖动衰减、飘字上飘淡出。
	 * @param MyGeometry 控件几何（未使用）
	 * @param InDeltaTime 帧间隔（秒）
	 */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** 单条推进：按日志类型刷新标题/血条/行动大字，并触发抖动与飘字；播完调 Runner->ResolveCombat。 */
	void AdvanceEntry();

	/** 战斗标题（如遭遇名或「第 N 回合」）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CombatTitleText;

	/** 我方血条（分子/分母来自日志快照）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> PlayerHPBar;

	/** 敌方血条（存活敌 HP 之和 / 初始之和）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> EnemyHPBar;

	/** 战斗日志滚动文本（WBP 中勾自动换行）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CombatLogText;

	/** 我方单位卡容器（可选；用于整卡受击抖动）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> PlayerCard;

	/** 敌方单位卡容器（可选；用于整卡受击抖动）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> EnemyCard;

	/** 我方头像占位（可选；后续由 WBP 内替换 Brush 提供立绘）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> PlayerAvatar;

	/** 敌方头像占位（可选；后续由 WBP 内替换 Brush 提供立绘）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> EnemyAvatar;

	/** 当前行动大字（可选；按日志类型上色，一眼看清刚发生什么）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LatestActionText;

	/** 敌方存活数量文本（可选；多敌人时显示「敌方 ×N」）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EnemyNameText;

	/** 逐条敌人血条容器（可选；放入 VerticalBox 等面板，敌人数量 >1 时按数量动态生成）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> EnemyHPRow;

	/** 逐条我方血条容器（可选；主角 + 参战队友，>1 人时按人数动态生成）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> PlayerHPRow;

	/** 飘字容器（可选；放入 CanvasPanel，伤害数字由代码动态创建后上飘淡出）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> FloatLayer;

	/** 玩家侧行动日志（可选；玩家出手/受击时追加，避免与敌方混在一起）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PlayerLogText;

	/** 敌方行动日志（可选；敌方出手或挨打时追加）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EnemyLogText;

	/** 单条日志播放间隔（秒）；1.0 秒是「看得清」与「不拖沓」的折中值。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.1"))
	float EntryPlayInterval = 1.0f;

	/** 血条向目标值插值的速度（越小掉血越有「削减感」）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Feedback", meta = (ClampMin = "0"))
	float BarInterpSpeed = 4.f;

	/** 整卡抖动时长（秒）；必须小于 EntryPlayInterval，否则会被下一条打断。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Feedback", meta = (ClampMin = "0.05"))
	float ShakeDuration = 0.32f;

	/** 整卡抖动幅度（像素）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Feedback", meta = (ClampMin = "0"))
	float ShakeAmplitude = 18.f;

	/** 命中/大失败条目的额外停顿时间（秒），用于制造打击定格感。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Feedback", meta = (ClampMin = "0"))
	float HitStopDuration = 0.12f;

	/** 飘字寿命（秒）；战斗日志是逐条回放的，必须留足阅读时间。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Feedback", meta = (ClampMin = "0.1"))
	float FloatingTextLife = 2.2f;

	/** 飘字上飘距离（像素）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Feedback", meta = (ClampMin = "0"))
	float FloatingTextRise = 70.f;

	/** 单侧日志最多保留行数（超出裁掉最早的行，防止文本溢出面板）。 */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Feedback", meta = (ClampMin = "1"))
	int32 MaxSideLogLines = 6;

private:
	/** 一条飘字的运行时数据（非反射，仅 C++ 内部使用）。 */
	struct FFloatingTextRuntime
	{
		/** 飘字控件（弱引用，控件销毁后自动失效）。 */
		TWeakObjectPtr<UTextBlock> Text;

		/** 生成位置（Canvas 槽位像素坐标）。 */
		FVector2D StartPos = FVector2D::ZeroVector;

		/** 剩余寿命（秒）。 */
		float Remaining = 0.f;

		/** 水平漂移方向（±1），避免多条飘字完全重叠。 */
		float DriftDir = 1.f;
	};

	/**
	 * 按日志类型取行动大字的颜色。
	 * @param InLogType 日志条目类型
	 * @return 用于 TextBlock 的显示颜色
	 */
	FLinearColor GetLogColor(EILCombatLogType InLogType) const;

	/**
	 * 多敌人时按数量重建逐条血条控件。
	 * @param EnemyCount 敌人数量（≤1 时清空容器，退回汇总血条）
	 */
	void RebuildEnemyBars(int32 EnemyCount);

	/**
	 * 把一条日志的逐敌人 HP 快照写入分条血条的目标百分比。
	 * @param EnemyHPs 各敌人 HP（为空表示无快照，直接跳过）
	 */
	void ApplyEnemyHPSnapshot(const TArray<int32>& EnemyHPs);

	/**
	 * 我方多单位时按人数重建分条血条（≤1 人时清空容器，退回汇总血条）。
	 * @param AllyCount 我方人数（含主角）
	 */
	void RebuildAllyBars(int32 AllyCount);

	/**
	 * 把一条日志的我方 HP 快照写入分条血条的目标百分比。
	 * @param AllyHPs 各友方 HP（索引 0 为主角；为空表示无快照，直接跳过）
	 */
	void ApplyAllyHPSnapshot(const TArray<int32>& AllyHPs);

	/**
	 * 生成一条上飘的结果文字（伤害/闪避等）。
	 * @param InText 显示文本
	 * @param InColor 文字颜色
	 * @param bEnemySide 是否为敌方侧（决定生成在右半区还是左半区）
	 */
	void SpawnFloatingText(const FText& InText, const FLinearColor& InColor, bool bEnemySide);

	/**
	 * 推进所有飘字并回收到期控件。
	 * @param InDeltaTime 帧间隔（秒）
	 */
	void UpdateFloatingTexts(float InDeltaTime);

	/**
	 * 对一张单位卡施加衰减抖动位移。
	 * @param Card 目标控件（为空则直接跳过）
	 * @param RemainingTime 抖动剩余时间（本函数内递减）
	 * @param InDeltaTime 帧间隔（秒）
	 */
	void ApplyShake(UWidget* Card, float& RemainingTime, float InDeltaTime);

	/**
	 * 追加一条日志到指定栏，并按 MaxSideLogLines 裁剪最早的行。
	 * @param Accumulated 该栏的累积文本（原地修改）
	 * @param Target 该栏文本控件（可为空，为空时只维护累积文本）
	 * @param Message 追加的日志文本
	 */
	void AppendSideLog(FString& Accumulated, UTextBlock* Target, const FText& Message);

	/** 玩家侧日志累积文本。 */
	FString PlayerLogAccumulated;

	/** 敌方侧日志累积文本。 */
	FString EnemyLogAccumulated;

	/** 逐条推进循环计时器。 */
	FTimerHandle EntryTimerHandle;

	/** 回放日志缓存（进入面板时从运行器整体拷贝）。 */
	TArray<FILCombatLogEntry> CachedLog;

	/** 当前播放到的条目下标。 */
	int32 CurrentEntryIndex = 0;

	/** 我方血条分母（取首条快照=战斗开始时 HP）。 */
	int32 PlayerMaxHP = 1;

	/** 敌方血条分母（取首条快照=敌方初始 HP 之和）。 */
	int32 EnemyInitialHP = 1;

	/** 累计日志文本（换行拼接，直接整段 SetText）。 */
	FString AccumulatedText;

	/** 我方血条当前显示百分比（逐帧向目标值插值）。 */
	float PlayerDisplayPercent = 1.f;

	/** 我方血条目标百分比（AdvanceEntry 写入，NativeTick 追赶）。 */
	float PlayerTargetPercent = 1.f;

	/** 敌方汇总血条当前显示百分比。 */
	float EnemyDisplayPercent = 1.f;

	/** 敌方汇总血条目标百分比。 */
	float EnemyTargetPercent = 1.f;

	/** 我方整卡抖动剩余时间（秒）。 */
	float PlayerShakeTime = 0.f;

	/** 敌方整卡抖动剩余时间（秒）。 */
	float EnemyShakeTime = 0.f;

	/** 逐条敌人血条控件（多敌人时才填充）。 */
	TArray<TObjectPtr<UProgressBar>> EnemyHPBars;

	/** 逐条敌人血条分母（取自首条快照）。 */
	TArray<int32> EnemyMaxHPs;

	/** 逐条敌人血条当前显示百分比。 */
	TArray<float> EnemyBarDisplayPercents;

	/** 逐条敌人血条目标百分比。 */
	TArray<float> EnemyBarTargetPercents;

	/** 逐条我方血条控件（主角 + 队友，>1 人时才填充）。 */
	TArray<TObjectPtr<UProgressBar>> AllyHPBars;

	/** 逐条我方血条分母（取自首条快照）。 */
	TArray<int32> AllyMaxHPs;

	/** 逐条我方血条当前显示百分比。 */
	TArray<float> AllyBarDisplayPercents;

	/** 逐条我方血条目标百分比。 */
	TArray<float> AllyBarTargetPercents;

	/** 正在播放的飘字列表。 */
	TArray<FFloatingTextRuntime> FloatingTexts;

	/** 对话运行器弱引用。 */
	TWeakObjectPtr<UILDialogueRunner> RunnerPtr;
};