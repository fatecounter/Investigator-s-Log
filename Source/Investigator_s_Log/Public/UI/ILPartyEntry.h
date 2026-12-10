// 队伍页面单行条目控件。
// 设计约束：本类不认识 GameSession、不引用 ILPlayerModel，只接收页面已解析好的展示数据，
// 保持「UI 不反向写数据」的单向数据流；除名字外所有控件均可缺省，保证最小 WBP 即可验收。

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ILPartyEntry.generated.h"

class UImage;
class UProgressBar;
class UTextBlock;
class UTexture2D;

/**
 * 队伍页面单行条目：头像 + 名字 + HP/SAN 条 + 状态文字。
 */
UCLASS()
class UILPartyEntry : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * 填充本条目展示内容。
	 * 刻意不加 UFUNCTION：本轮无蓝图调用需求，且可避开 UHT 对非 BlueprintType 结构体参数的限制。
	 * @param InDisplayName 显示名（主角用 WBP 配置名，NPC 用成员表名字或 MemberId 兜底）
	 * @param InPortrait    头像纹理；为空时折叠头像控件，避免出现白色空框
	 * @param InHPPercent   HP 百分比 0-1；小于 0 表示不显示血条
	 * @param InSANPercent  SAN 百分比 0-1；小于 0 表示不显示 SAN 条
	 * @param InStatusText  状态文案（如「已背叛」「濒临崩溃」）；为空则不显示状态文字
	 * @param bInNameRed    名字是否标红（用于背叛状态标记）
	 */
	void SetupEntry(const FText& InDisplayName,
		UTexture2D* InPortrait,
		float InHPPercent,
		float InSANPercent,
		const FText& InStatusText,
		bool bInNameRed);

protected:
	/** 名字（必填：WBP 缺少该控件会在控件蓝图编译期报错，这是唯一强制项）。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> NameText;

	/** 头像（可选；未放置或无纹理时折叠）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> PortraitImage;

	/** 身份/职业文字（可选，本轮不写入内容，保持 WBP 默认设计）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoleText;

	/** HP 条（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> HPBar;

	/** SAN 条（可选）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> SANBar;

	/** 状态文字（可选，显示「已背叛」「濒临崩溃」）。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;
};