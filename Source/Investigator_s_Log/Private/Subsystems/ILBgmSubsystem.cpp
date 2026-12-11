#include "Subsystems/ILBgmSubsystem.h"

#include "Components/AudioComponent.h"
#include "Data/ILGameSettings.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

void UILBgmSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// 起播由 UILGameInstance::OnStart 触发：UE5.8 的 UGameInstance::OnStart 是虚函数而非委托，
	// 无法在这里绑定回调；Init 阶段世界也尚未创建，因此这里只初始化音量

	// 音量初值直接取项目设置，保证设计师改的数值在首次起播时就生效
	if (const UILGameSettings* Settings = GetDefault<UILGameSettings>())
	{
		CurrentVolume = FMath::Clamp(Settings->BgmVolume, 0.f, 1.f);
	}
}

void UILBgmSubsystem::Deinitialize()
{
	// 停止并释放组件：PIE 多次启动时若不停，音乐会在编辑器里叠加残留
	if (BGMComponent)
	{
		BGMComponent->Stop();
		BGMComponent = nullptr;
	}
	CurrentBGM = nullptr;

	Super::Deinitialize();
}

void UILBgmSubsystem::PlayBGM(USoundBase* InSound, float InFadeTime, bool bInLoop)
{
	USoundBase* TargetSound = InSound;
	if (!TargetSound)
	{
		// 未显式指定曲目时回退到项目设置里的默认曲目，方便关卡蓝图只调「播 BGM」
		const UILGameSettings* Settings = GetDefault<UILGameSettings>();
		TargetSound = Settings ? Settings->BackgroundMusic.LoadSynchronous() : nullptr;
	}
	if (!TargetSound)
	{
		return;
	}

	// 同一首且仍在响：什么都不做。换关后音频设备已接管该声音，
	// 这里的判定是音乐不被打断重播的关键
	if (CurrentBGM == TargetSound && IsBGMPlaying())
	{
		return;
	}

	// 换曲前先停旧曲，避免两首同时叠加
	if (BGMComponent && BGMComponent->IsPlaying())
	{
		BGMComponent->Stop();
	}

	StartSound(TargetSound, InFadeTime, bInLoop);
}

void UILBgmSubsystem::StartSound(USoundBase* InSound, float InFadeTime, bool bInLoop)
{
	const UGameInstance* GameInst = GetGameInstance();
	UWorld* World = GameInst ? GameInst->GetWorld() : nullptr;
	if (!World || !InSound)
	{
		return;
	}

	// bPersistAcrossLevelTransition=true：切关卡时该声音由音频设备迁移而非被掐断；
	// bAutoDestroy=!bInLoop：循环曲目由本子系统长期持有，一次性曲目播完自动回收
	BGMComponent = UGameplayStatics::CreateSound2D(
		World,
		InSound,
		CurrentVolume,
		1.f,
		0.f,
		nullptr,
		/*bPersistAcrossLevelTransition=*/true,
		/*bAutoDestroy=*/!bInLoop);

	if (!BGMComponent)
	{
		return;
	}

	if (InFadeTime > KINDA_SMALL_NUMBER)
	{
		// 第二个参数是「淡入结束时的相对音量系数」，不是绝对音量；
		// 绝对音量已由 CreateSound2D 的 VolumeMultiplier 设定，这里传 1 表示不额外衰减
		BGMComponent->FadeIn(InFadeTime, 1.f);
	}
	else
	{
		BGMComponent->Play();
	}

	// 记录逻辑曲目：组件跨关被引擎迁移后当前指针可能变化，但曲目判定依然成立
	CurrentBGM = InSound;
}

void UILBgmSubsystem::StopBGM(float InFadeTime)
{
	if (BGMComponent && BGMComponent->IsPlaying())
	{
		if (InFadeTime > KINDA_SMALL_NUMBER)
		{
			BGMComponent->FadeOut(InFadeTime, 0.f);
		}
		else
		{
			BGMComponent->Stop();
		}
	}

	// 立即清空逻辑曲目：淡出期间再请求播放同一首时必须重新起播，
	// 否则会被「同曲不重播」判定拦住而导致音乐永久静音
	CurrentBGM = nullptr;
}

void UILBgmSubsystem::SetBGMVolume(float InVolume)
{
	CurrentVolume = FMath::Clamp(InVolume, 0.f, 1.f);

	// 音量同时写入已存在的组件，保证运行中调节立刻生效
	if (BGMComponent)
	{
		BGMComponent->SetVolumeMultiplier(CurrentVolume);
	}
}

bool UILBgmSubsystem::IsBGMPlaying() const
{
	return BGMComponent != nullptr && BGMComponent->IsPlaying();
}

void UILBgmSubsystem::PlayDefaultBGM(float InFadeTime)
{
	const UILGameSettings* Settings = GetDefault<UILGameSettings>();
	if (!Settings)
	{
		return;
	}

	// 美术尚未把曲目填进项目设置时静默跳过：早期开发阶段不该因为没配音频而报错
	USoundBase* DefaultSound = Settings->BackgroundMusic.LoadSynchronous();
	if (!DefaultSound)
	{
		return;
	}

	PlayBGM(DefaultSound, InFadeTime, /*bInLoop=*/true);
}
