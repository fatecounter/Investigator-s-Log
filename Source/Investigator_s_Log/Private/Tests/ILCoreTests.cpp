#include "Misc/AutomationTest.h"

#include "Core/ILAttributes.h"
#include "Core/ILCheckSystem.h"
#include "Core/ILCombatSystem.h"
#include "Core/ILTimeState.h"
#include "Quest/ILQuestLibrary.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * 属性派生值测试：HP/SAN 公式与步数池区间。
 * 覆盖策划数值框架的核心公式边界。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FILCoreAttributesTest,
	"Investigator.Logic.Core.Attributes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FILCoreAttributesTest::RunTest(const FString& Parameters)
{
	FILAttributes Attr;
	Attr.STR = 11;
	Attr.CON = 13;
	Attr.POW = 12;
	Attr.INT = 10;

	// HP = (STR + CON) / 2 + 2 = 14（整数除法向下取整）
	TestEqual(TEXT("MaxHP 应为 (11+13)/2+2 = 14"), Attr.GetMaxHP(), 14);
	// SAN = POW × 3 = 36
	TestEqual(TEXT("MaxSAN 应为 12*3 = 36"), Attr.GetMaxSAN(), 36);
	// 步数池应落在策划常见区间 [8, 25]
	TestTrue(TEXT("INT=10 时步数池应在 8-25 区间内"),
		Attr.GetStepBudget() >= 8 && Attr.GetStepBudget() <= 25);

	return true;
}

/**
 * 检定测试：难度折算（向下取整）与 d100 判定边界（96-100 大失败）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FILCoreCheckTest,
	"Investigator.Logic.Core.Check",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FILCoreCheckTest::RunTest(const FString& Parameters)
{
	// 难度折算：向下取整
	TestEqual(TEXT("困难 65 → 32"), UILCheckSystem::GetEffectiveTarget(65, EILDifficulty::Hard), 32);
	TestEqual(TEXT("极难 65 → 13"), UILCheckSystem::GetEffectiveTarget(65, EILDifficulty::Extreme), 13);
	// 极低技能打极难取整为 0，应被钳到 1（保证永远有成功可能）
	TestEqual(TEXT("目标值最小为 1"), UILCheckSystem::GetEffectiveTarget(3, EILDifficulty::Extreme), 1);

	// 固定种子循环：验证点数范围与 96-100 大失败边界
	// 技能 99 打普通（目标 99）：只有 96-100 会失败，其中 96-99 必须判为大失败
	FRandomStream Stream(12345);
	for (int32 i = 0; i < 2000; ++i)
	{
		FILDiceRoll Roll;
		UILCheckSystem::RollCheck(99, EILDifficulty::Regular, Stream, Roll);
		TestTrue(TEXT("掷骰结果在 1-100 之间"), Roll.RawRoll >= 1 && Roll.RawRoll <= 100);
		if (Roll.RawRoll >= 96)
		{
			TestEqual(TEXT("96-100 必须是 CriticalFailure"),
				static_cast<int32>(Roll.Result), static_cast<int32>(EILRollResult::CriticalFailure));
		}
	}
	return true;
}

/**
 * 时间/步数/昏迷测试：限步消耗、自由段语义、昏迷记账（隐藏机制数据源）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FILCoreTimeTest,
	"Investigator.Logic.Core.Time",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FILCoreTimeTest::RunTest(const FString& Parameters)
{
	FILTimeState Time;

	// 限步段：3 步池，第 4 次消耗必须被拒绝
	Time.BeginScene(3);
	TestTrue(TEXT("第 1 步消耗成功"), Time.TrySpendStep());
	TestTrue(TEXT("第 2 步消耗成功"), Time.TrySpendStep());
	TestTrue(TEXT("第 3 步消耗成功"), Time.TrySpendStep());
	TestFalse(TEXT("步数耗尽后必须失败"), Time.TrySpendStep());
	TestEqual(TEXT("剩余步数为 0"), Time.GetRemainingSteps(), 0);

	// 自由段：恒成功且不计数，剩余步数返回 -1 表示无限
	Time.BeginScene(0);
	TestTrue(TEXT("自由段恒成功"), Time.TrySpendStep());
	TestEqual(TEXT("自由段剩余步数返回 -1"), Time.GetRemainingSteps(), -1);

	// 昏迷记账：次数与浪费时间同步累加，终章难度加成等于昏迷次数
	Time.ApplyFaint(2);
	Time.ApplyFaint(2);
	TestEqual(TEXT("昏迷次数应为 2"), Time.FaintCount, 2);
	TestEqual(TEXT("浪费小时数应为 4"), Time.WastedHours, 4);
	TestEqual(TEXT("终章难度加成等于昏迷次数"), Time.GetFinaleDifficultyBonus(), 2);

	return true;
}

/**
 * 战斗系统测试：构造截断、确定性结算、终局与日志快照单调性。
 * 覆盖策划战斗数值表的核心规则边界（闪避上限/同种子复现/HP 快照）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FILCoreCombatTest,
	"Investigator.Logic.Core.Combat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FILCoreCombatTest::RunTest(const FString& Parameters)
{
	// 测试模型：STR/CON=12（MaxHP=14）、DEX=14、格斗 45、当前 HP 满
	FILPlayerModel Model;
	Model.Attributes.STR = 12;
	Model.Attributes.CON = 12;
	Model.Attributes.DEX = 14;
	Model.Skills.Values.Add(EILSkill::Fighting, 45);
	Model.CurrentHP = 14;
	const FText PlayerName = FText::FromString(TEXT("调查员"));

	// ① 闪避 = DEX×3 且上限 90：DEX=40 应截断为 90
	FILPlayerModel HighDexModel = Model;
	HighDexModel.Attributes.DEX = 40;
	const FILCombatantDef HighDexDef = UILCombatSystem::MakeCombatantFromModel(HighDexModel, PlayerName);
	TestEqual(TEXT("DEX=40 时闪避应截断为 90"), HighDexDef.Evade, 90);

	// 敌人模板：码头流氓（HP8/DEX12/闪避36/格斗35/1d3）
	FILCombatantDef Thug;
	Thug.UnitId = TEXT("Thug_1");
	Thug.DisplayName = FText::FromString(TEXT("码头流氓"));
	Thug.MaxHP = 8;
	Thug.DEX = 12;
	Thug.Evade = 36;
	Thug.CombatSkill = 35;
	Thug.DamageMin = 1;
	Thug.DamageMax = 3;

	// ② 固定种子确定性：同种子两次整场结算结果完全一致
	FILCombatResult ResultA, ResultB;
	{
		FRandomStream StreamA(12345);
		TArray<FILCombatantDef> AlliesA = { UILCombatSystem::MakeCombatantFromModel(Model, PlayerName) };
		TArray<FILCombatantDef> EnemiesA = { UILCombatSystem::MakeEnemy(Thug) };
		UILCombatSystem::RunFullCombat(AlliesA, EnemiesA, StreamA, ResultA);
	}
	{
		FRandomStream StreamB(12345);
		TArray<FILCombatantDef> AlliesB = { UILCombatSystem::MakeCombatantFromModel(Model, PlayerName) };
		TArray<FILCombatantDef> EnemiesB = { UILCombatSystem::MakeEnemy(Thug) };
		UILCombatSystem::RunFullCombat(AlliesB, EnemiesB, StreamB, ResultB);
	}
	TestEqual(TEXT("同种子两场战斗日志条数一致"), ResultA.Log.Num(), ResultB.Log.Num());
	TestEqual(TEXT("同种子两场战斗胜负一致"),
		static_cast<int32>(ResultA.bPlayerVictory), static_cast<int32>(ResultB.bPlayerVictory));
	TestEqual(TEXT("同种子两场战斗 HP 净变化一致"), ResultA.PlayerNetHpDelta, ResultB.PlayerNetHpDelta);

	// ③ 首条为回合头且携带初始 HP 快照（UI 血条分母来源）
	TestTrue(TEXT("首条日志应为回合头"),
		ResultA.Log.Num() > 0 && ResultA.Log[0].LogType == EILCombatLogType::TurnHeader);
	if (ResultA.Log.Num() > 0)
	{
		TestEqual(TEXT("首条快照玩家 HP 应为 14"), ResultA.Log[0].PlayerHPAfter, 14);
		TestEqual(TEXT("首条快照敌方 HP 之和应为 8"), ResultA.Log[0].EnemyHPAfter, 8);
	}

	// ④ 玩家 HP=1 对教团打手×2：残局必败且末条为 CombatEnd
	FILPlayerModel FragileModel = Model;
	FragileModel.CurrentHP = 1;
	FILCombatantDef CultThug;
	CultThug.UnitId = TEXT("CultThug_1");
	CultThug.DisplayName = FText::FromString(TEXT("教团打手"));
	CultThug.MaxHP = 10;
	CultThug.DEX = 11;
	CultThug.Evade = 33;
	CultThug.CombatSkill = 45;
	CultThug.DamageMin = 1;
	CultThug.DamageMax = 4;
	FILCombatResult FragileResult;
	{
		FRandomStream Stream(777);
		TArray<FILCombatantDef> Allies = { UILCombatSystem::MakeCombatantFromModel(FragileModel, PlayerName) };
		TArray<FILCombatantDef> Cultists = { UILCombatSystem::MakeEnemy(CultThug), UILCombatSystem::MakeEnemy(CultThug) };
		UILCombatSystem::RunFullCombat(Allies, Cultists, Stream, FragileResult);
	}
	TestFalse(TEXT("HP=1 对双打手应判负"), FragileResult.bPlayerVictory);
	TestTrue(TEXT("末条日志应为 CombatEnd"),
		FragileResult.Log.Num() > 0 && FragileResult.Log.Last().LogType == EILCombatLogType::CombatEnd);

	// ⑤ 玩家 HP 快照单调不增且非负（血条动画一致性前提）
	for (int32 i = 0; i < ResultA.Log.Num(); ++i)
	{
		TestTrue(TEXT("玩家 HP 快照应非负"), ResultA.Log[i].PlayerHPAfter >= 0);
		if (i > 0)
		{
			TestTrue(TEXT("玩家 HP 快照应单调不增"),
				ResultA.Log[i].PlayerHPAfter <= ResultA.Log[i - 1].PlayerHPAfter);
		}
	}

	return true;
}

/**
 * 任务系统测试：幕前缀解析、幕序与支线状态判定。
 * 覆盖任务页面「主线进度 / 已解锁支线 / 已完成支线」三块内容的数据推导规则。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FILCoreQuestTest,
	"Investigator.Logic.Core.Quest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FILCoreQuestTest::RunTest(const FString& Parameters)
{
	// ① 幕前缀：取首个下划线之前的部分，与对话节点命名约定一致
	TestTrue(TEXT("Home_Diary_Entry 的幕前缀应为 Home"),
		UILQuestLibrary::GetActPrefixFromNodeId(FName(TEXT("Home_Diary_Entry"))) == FName(TEXT("Home")));
	TestTrue(TEXT("Prologue_Entry 的幕前缀应为 Prologue"),
		UILQuestLibrary::GetActPrefixFromNodeId(FName(TEXT("Prologue_Entry"))) == FName(TEXT("Prologue")));
	TestTrue(TEXT("无下划线的 Id 应原样返回"),
		UILQuestLibrary::GetActPrefixFromNodeId(FName(TEXT("NoUnderscore"))) == FName(TEXT("NoUnderscore")));
	TestTrue(TEXT("空 Id 应返回 None"),
		UILQuestLibrary::GetActPrefixFromNodeId(NAME_None).IsNone());

	// ② 幕序：Prologue(0) → Dock(1) → Tavern(2) → Home(3) → Warehouse(4)
	TestEqual(TEXT("Dock 幕序应为 1"), UILQuestLibrary::GetActOrder(FName(TEXT("Dock"))), 1);
	TestEqual(TEXT("Warehouse 幕序应为 4"), UILQuestLibrary::GetActOrder(FName(TEXT("Warehouse"))), 4);
	TestEqual(TEXT("未知幕应返回 INDEX_NONE"), UILQuestLibrary::GetActOrder(FName(TEXT("Unknown"))), INDEX_NONE);

	// ③ 支线三态：解锁节点未访问 → 未解锁；访问后 → 进行中；完成节点访问后 → 已完成
	FILQuestRow Row;
	Row.Kind = EILQuestKind::Side;
	Row.ActPrefix = FName(TEXT("Home"));
	Row.UnlockNodeId = FName(TEXT("Home_Trash_Entry"));
	Row.CompleteNodeId = FName(TEXT("Home_Trash_Done"));

	auto NoFlag = [](FName) { return false; };

	TestEqual(TEXT("未访问解锁节点应判为未解锁"),
		static_cast<int32>(UILQuestLibrary::ResolveQuestState(Row, TSet<FName>(), NoFlag)),
		static_cast<int32>(EILQuestState::Locked));

	TSet<FName> VisitedNodes;
	VisitedNodes.Add(FName(TEXT("Home_Trash_Entry")));
	TestEqual(TEXT("访问解锁节点后应判为进行中"),
		static_cast<int32>(UILQuestLibrary::ResolveQuestState(Row, VisitedNodes, NoFlag)),
		static_cast<int32>(EILQuestState::Active));

	VisitedNodes.Add(FName(TEXT("Home_Trash_Done")));
	TestEqual(TEXT("访问完成节点后应判为已完成"),
		static_cast<int32>(UILQuestLibrary::ResolveQuestState(Row, VisitedNodes, NoFlag)),
		static_cast<int32>(EILQuestState::Completed));

	// ④ 完成旗标优先于节点：读档中途进入支线时完成态不应丢失
	FILQuestRow FlagRow = Row;
	FlagRow.CompleteFlag = FName(TEXT("HomeIntroDone"));
	auto HasHomeFlag = [](FName Flag) { return Flag == FName(TEXT("HomeIntroDone")); };
	TestEqual(TEXT("完成旗标已设置时应直接判为已完成"),
		static_cast<int32>(UILQuestLibrary::ResolveQuestState(FlagRow, TSet<FName>(), HasHomeFlag)),
		static_cast<int32>(EILQuestState::Completed));

	// ⑤ 解锁节点留空视为开局解锁（剧情上本就存在的支线）
	FILQuestRow OpenRow;
	OpenRow.Kind = EILQuestKind::Side;
	TestEqual(TEXT("未配解锁节点的支线应开局即为进行中"),
		static_cast<int32>(UILQuestLibrary::ResolveQuestState(OpenRow, TSet<FName>(), NoFlag)),
		static_cast<int32>(EILQuestState::Active));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
