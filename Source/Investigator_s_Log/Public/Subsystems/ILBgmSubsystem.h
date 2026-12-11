#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ILBgmSubsystem.generated.h"

class UAudioComponent;
class USoundBase;
class UWorld;

/**
 * 背景音乐（BGM）服务：常驻 2D 音乐播放，切换关卡不中断。
 *
 * 存在意义：本项目用非无缝 OpenLevel 切幕，GameMode 与 PlayerController 每关重建，
 * 因此音乐不能由关卡内 Actor 或 GameMode 持有。本子系统挂在 GameInstance 上（跨关不销毁），
 * 并让音频组件以 bPersistAcrossLevelTransition 方式播放——换关时由音频设备接管正在响的声音，
 * 避免每进一幕音乐从头重来。
 *
 * 默认曲目不在代码里硬编码：由项目设置（UILGameSettings）里的软引用资产提供，
 * 美术导入 .wav 后只改配置、无需重新编译。
 */
UCLASS()
class UILBgmSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * 注册 GameInstance 启动回调。
	 * GameInstance::Init 阶段世界尚未创建，无法创建 2D 音频组件，
	 * 因此实际起播推迟到 OnStart（此时首个世界已创建完成）。
	 */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 停止播放并解绑回调，避免 PIE 反复启动时残留重复监听。 */
	virtual void Deinitialize() override;

	/**
	 * 播放指定背景音乐（与当前正在播放的曲目相同则忽略，天然幂等）。
	 * @param InSound    要播放的音乐资产；传入空指针时回退到项目设置里的默认曲目
	 * @param InFadeTime 淡入时长（秒）；小于等于 0 表示立即满音量播放
	 * @param bInLoop    是否为循环曲目。循环本身由 SoundWave 资产的 Looping 开关决定，
	 *                   本参数只决定「播完是否自动销毁组件」（非循环曲目播完自动回收）
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void PlayBGM(USoundBase* InSound, float InFadeTime = 1.0f, bool bInLoop = true);

	/**
	 * 停止背景音乐。
	 * @param InFadeTime 淡出时长（秒）；小于等于 0 表示立即停止
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void StopBGM(float InFadeTime = 1.0f);

	/**
	 * 设置背景音乐音量（同时作用于正在播放的曲目与后续起播的曲目）。
	 * @param InVolume 目标音量倍数，内部钳制到 [0, 1]
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void SetBGMVolume(float InVolume);

	/** 取当前曲目（调试与「同一首不重播」判定的依据）。 */
	UFUNCTION(BlueprintPure, Category = "Audio")
	USoundBase* GetCurrentBGM() const { return CurrentBGM; }

	/** 是否有音乐正在响（组件失效或已播完返回 false）。 */
	UFUNCTION(BlueprintPure, Category = "Audio")
	bool IsBGMPlaying() const;

	/**
	 * 起播项目设置中的默认曲目（未配置或已在播放时什么都不做）。
	 * @param InFadeTime 淡入时长（秒）
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void PlayDefaultBGM(float InFadeTime = 1.5f);

private:
	/**
	 * 创建音频组件并起播（调用方负责同曲判定与停旧曲）。
	 * @param InSound    已确认非空的音乐资产
	 * @param InFadeTime 淡入时长（秒）
	 * @param bInLoop    是否循环曲目（决定播完是否自毁）
	 */
	void StartSound(USoundBase* InSound, float InFadeTime, bool bInLoop);

	/** 当前曲目（逻辑记录：音频组件跨关被引擎迁移后，该记录仍可信）。 */
	UPROPERTY()
	TObjectPtr<USoundBase> CurrentBGM;

	/** 常驻 2D 音频组件；由本子系统统一持有与停止。 */
	UPROPERTY()
	TObjectPtr<UAudioComponent> BGMComponent;

	/** 当前音量倍数，重新起播时沿用。 */
	float CurrentVolume = 0.6f;
};
