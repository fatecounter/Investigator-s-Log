# 旁白节点统计与分类报告（自动生成，勿手改）

> 数据源：`Content\Data\Dialogue\DT_Dialogue_Chapter1_Source.json`（读取方式：list，共 113 节点）

## 总览

| 指标 | 数值 |
|---|---|
| 总节点数 | 113 |
| Narrator 节点数 | 55 |
| 可剥离（纯氛围） | 30 |
| 剧情承载保留 | 25 |
| 入口强制保留 | 0 |
| 连续旁白链 | 0 条 |

## 表 1：可剥离清单（纯氛围旁白）

| NodeId | 区域 | 建议Order | 前驱 | 后继 | 原文（前40字） |
|---|---|---|---|---|---|
| Prologue_SpyOK | Prologue | 1 | Prologue_Entry(Choices[2].SuccessNodeId) | Prologue_Converge | 雾里有人影一闪，再定睛只剩白茫。船夫顺着你的目光看去，脸色一僵。 |
| Prologue_SpyNo | Prologue | 2 | Prologue_Entry(Choices[2].FailureNodeId) | Prologue_Converge | 什么也看不清。船夫像是知道你在找什么，主动开口了：别盯着看。 |
| Dock_F_Ob_OK | Dock | 1 | Dock_Entry(Choices[2].SuccessNodeId) | Dock_F_Converge | 你注意到工头袖口沾着黑灰，像去过废仓库。他没察觉你盯着看。 |
| Dock_F_Ob_No | Dock | 2 | Dock_Entry(Choices[2].FailureNodeId) | Dock_F_Converge | 没看出什么特别的。工头被你看得不自在：看什么？……又是来找人的吧。 |
| Dock_Q11_Calm_No | Dock | 3 | Dock_Q11_Entry(Choices[0].FailureNodeId) | Dock_Q11_End | 他抱住头，不再说话。 |
| Dock_Q11_Cycle_No | Dock | 4 | Dock_Q11_Entry(Choices[1].FailureNodeId) | Dock_Q11_End | 他浑身发抖，口齿不清。 |
| Dock_MG_Psych_OK | Dock | 5 | Dock_MG_Entry(Choices[2].SuccessNodeId) | Dock_MG_Converge | 你判断她暂时没有敌意，只是戒备惯了。 |
| Dock_MG_Psych_No | Dock | 6 | Dock_MG_Entry(Choices[2].FailureNodeId) | Dock_MG_Converge | 难以判断她的来意，你绷紧了神经。 |
| Dock_Workers_No | Dock | 7 | Dock_Hub(Choices[0].FailureNodeId) | Dock_Hub | 工人们见你靠近，纷纷散开，不肯多说。 |
| Tavern_D_Ob_OK | Tavern | 1 | Tavern_Entry(Choices[2].SuccessNodeId) | Tavern_D_Converge | 墙角坐着一个壮汉，一直没抬头，像在等什么人。多丽丝（顺着你的目光）：别盯着他看。 |
| Tavern_D_Ob_No | Tavern | 2 | Tavern_Entry(Choices[2].FailureNodeId) | Tavern_D_Converge | 没看出什么。 |
| Tavern_Psych_OK | Tavern | 3 | Tavern_D_Converge(Choices[2].SuccessNodeId) | Tavern_Warn | 她手指绞着抹布，确有难言之隐。 |
| Tavern_Psych_No | Tavern | 4 | Tavern_D_Converge(Choices[2].FailureNodeId) | Tavern_Warn | 看不出什么。 |
| Tavern_Q13_Question_OK | Tavern | 5 | Tavern_Q13_Watch(Choices[1].SuccessNodeId) | Tavern_Q13_End | 他慌乱间露出马脚，你逼问出他今晚要去码头仓库「接新人」。他丢下酒钱夺门而逃。 |
| Tavern_Q13_Win | Tavern | 6 | Tavern_Q13_Caught(Choices[0].VictoryNodeId); Tavern_Q13_Caught(Choices[0].SuccessNodeId) | Tavern_Q13_End | 流氓捂着头跌跌撞撞逃出门去。酒馆里死一般安静，多丽丝默默递来一块干净的布。 |
| Tavern_Q13_Faint | Tavern | 7 | Tavern_Q13_Caught(Choices[0].DefeatNodeId) | Tavern_Q13_End | 眼前一黑。醒来时你躺在酒馆后巷，浑身酒气，头还在嗡嗡作响——他们把你扔了出来。多 |
| Tavern_R_Ob_OK | Tavern | 8 | Tavern_Ruth_Entry(Choices[2].SuccessNodeId) | Tavern_R_Converge | 她眼睛红肿，显然哭过，却把相机攥得死紧。 |
| Tavern_R_Ob_No | Tavern | 9 | Tavern_Ruth_Entry(Choices[2].FailureNodeId) | Tavern_R_Converge | 没看出什么。 |
| Tavern_Q22_Editor_No | Tavern | 10 | Tavern_Q22_Entry(Choices[0].FailureNodeId) | Tavern_Q22_End | 主编矢口否认，把你往外赶。 |
| Tavern_Q22_Hand_No | Tavern | 11 | Tavern_Q22_Entry(Choices[1].FailureNodeId) | Tavern_Q22_End | 翻遍了存档间，无果。 |
| Home_Trash_No | Home | 1 | Home_Search(Choices[1].FailureNodeId) | Home_Search | 碎信被风吹散，你只拼出「别找我」三个字。 |
| Home_Paste_No | Home | 2 | Home_FollowUp(Choices[1].FailureNodeId) | Home_Exit | 只拼出「海里有……」。 |
| Home_Exit | Home | 3 | Home_F1(NextNodeId); Home_Paste_OK(NextNodeId); Home_Paste_No(NextNodeId); Home_Odd_OK(NextNodeId); Home_Odd_No(NextNodeId) | （收尾） | 线索都指向海边的老教堂。玛格丽特在码头尽头等着——工头袖口的黑灰、老水手的黑船、 |
| Warehouse_NoEmblem | Warehouse | 1 | Warehouse_Entry(Choices[0].FailureNodeId) | Warehouse_Encounter | 纹章被污物遮住，看不真切。 |
| Warehouse_Sneak_OK | Warehouse | 2 | Warehouse_Encounter(Choices[1].SuccessNodeId) | Warehouse_Tarp | 三人贴着货箱无声通过，避开了打手的视线。露丝攥着相机，大气都不敢出。 |
| Warehouse_Per_OK | Warehouse | 3 | Warehouse_Encounter(Choices[2].SuccessNodeId) | Warehouse_Tarp | 打手将信将疑，侧身让开一条路。（他盯着你们走过，手始终按在棍棒上） |
| Warehouse_FightWin | Warehouse | 4 | Warehouse_Encounter(Choices[0].VictoryNodeId); Warehouse_Encounter(Choices[0].SuccessNodeId); Warehouse_SneakFail(Choices[0].VictoryNodeId); Warehouse_SneakFail(Choices[0].SuccessNodeId); Warehouse_PerFail(Choices[0].VictoryNodeId); Warehouse_PerFail(Choices[0].SuccessNodeId) | Warehouse_Tarp | 两个打手瘫倒在货箱之间。玛格丽特抹了把军刀：走，趁他们没喊人。 |
| Warehouse_Faint | Warehouse | 5 | Warehouse_Encounter(Choices[0].DefeatNodeId); Warehouse_SneakFail(Choices[0].DefeatNodeId); Warehouse_PerFail(Choices[0].DefeatNodeId) | Warehouse_Tarp | 油灯在眼前晃成一片，后脑一沉，世界黑了下去。……你从地上醒来，后脑钝痛，油灯已经 |
| Warehouse_Tarp_No | Warehouse | 6 | Warehouse_Tarp(Choices[0].FailureNodeId) | Warehouse_ChapterEnd | 帆布下的轮廓一闪而过，油布滑腻腻的。你缩回了手——有些东西，不看比看更安全。 |
| Dock_Leave_End | Dock | 8 | Dock_Hub(Choices[1].SuccessNodeId) | （收尾） | 码头上能打听的都打听到了。海雾酒馆的招牌在雾中闪着微光——内森失踪前最后一晚，就 |

## 表 2：保留清单

| NodeId | 保留原因 |
|---|---|
| Prologue_Entry | bIsCheckpoint、Choices(3) |
| Prologue_Leave | TeleportTargetTag |
| Dock_Entry | bIsCheckpoint、Choices(3) |
| Dock_Q11_Calm_OK | GrantClues |
| Dock_Q11_Cycle_OK | GrantClues |
| Dock_Q11_End | GrantSkillPoints |
| Dock_Workers_OK | GrantClues |
| Tavern_Entry | bIsCheckpoint、Choices(3) |
| Tavern_News | GrantClues |
| Tavern_Q13_Watch | Choices(2) |
| Tavern_Q13_Trail_OK | GrantClues |
| Tavern_Q13_End | GrantSkillPoints |
| Tavern_Q22_Entry | Choices(2) |
| Tavern_Q22_Editor_OK | GrantClues |
| Tavern_Q22_Hand_OK | GrantClues |
| Tavern_Q22_End | GrantSkillPoints |
| Home_Entry | bIsCheckpoint、Choices(3) |
| Home_Diary | GrantClues |
| Home_Trash_OK | GrantClues |
| Home_Photo | GrantClues、SanDelta |
| Home_Paste_OK | GrantClues |
| Warehouse_Emblem | GrantClues |
| Warehouse_SneakFail | Choices(1)、NextLevelName |
| Warehouse_Tarp_OK | GrantClues、SanDelta |
| Warehouse_ChapterEnd | NextLevelName |

## 表 3：连续旁白链（将折叠为单次命中）

- （无可剥离的连续旁白链）

## 表 4：风险提示

- Dock_Entry 的选项[2] 直指旁白 Dock_F_Ob_No（短路后分支直达 Dock_F_Converge）
- Dock_Entry 的选项[2] 直指旁白 Dock_F_Ob_OK（短路后分支直达 Dock_F_Converge）
- Dock_Hub 的选项[0] 直指旁白 Dock_Workers_No（短路后分支直达 Dock_Hub）
- Dock_Hub 的选项[1] 直指旁白 Dock_Leave_End（短路后分支直达 对话收尾）
- Dock_Leave_End 的 NextNodeId 为空（本身是收尾旁白，短路后前驱直接收尾）
- Dock_MG_Entry 的选项[2] 直指旁白 Dock_MG_Psych_No（短路后分支直达 Dock_MG_Converge）
- Dock_MG_Entry 的选项[2] 直指旁白 Dock_MG_Psych_OK（短路后分支直达 Dock_MG_Converge）
- Dock_Q11_Entry 的选项[0] 直指旁白 Dock_Q11_Calm_No（短路后分支直达 Dock_Q11_End）
- Dock_Q11_Entry 的选项[1] 直指旁白 Dock_Q11_Cycle_No（短路后分支直达 Dock_Q11_End）
- Home_Exit 的 NextNodeId 为空（本身是收尾旁白，短路后前驱直接收尾）
- Home_Exit 被多路引用（5 处汇入）：Home_F1:NextNodeId, Home_Paste_OK:NextNodeId, Home_Paste_No:NextNodeId, Home_Odd_OK:NextNodeId, Home_Odd_No:NextNodeId
- Home_FollowUp 的选项[1] 直指旁白 Home_Paste_No（短路后分支直达 Home_Exit）
- Home_Search 的选项[1] 直指旁白 Home_Trash_No（短路后分支直达 Home_Search）
- Prologue_Entry 的选项[2] 直指旁白 Prologue_SpyNo（短路后分支直达 Prologue_Converge）
- Prologue_Entry 的选项[2] 直指旁白 Prologue_SpyOK（短路后分支直达 Prologue_Converge）
- Tavern_D_Converge 的选项[2] 直指旁白 Tavern_Psych_No（短路后分支直达 Tavern_Warn）
- Tavern_D_Converge 的选项[2] 直指旁白 Tavern_Psych_OK（短路后分支直达 Tavern_Warn）
- Tavern_Entry 的选项[2] 直指旁白 Tavern_D_Ob_No（短路后分支直达 Tavern_D_Converge）
- Tavern_Entry 的选项[2] 直指旁白 Tavern_D_Ob_OK（短路后分支直达 Tavern_D_Converge）
- Tavern_Q13_Caught 的选项[0] 直指旁白 Tavern_Q13_Win（短路后分支直达 Tavern_Q13_End）
- Tavern_Q13_Watch 的选项[1] 直指旁白 Tavern_Q13_Question_OK（短路后分支直达 Tavern_Q13_End）
- Tavern_Q13_Win 被多路引用（2 处汇入）：Tavern_Q13_Caught:Choices[0].VictoryNodeId, Tavern_Q13_Caught:Choices[0].SuccessNodeId
- Tavern_Q22_Entry 的选项[0] 直指旁白 Tavern_Q22_Editor_No（短路后分支直达 Tavern_Q22_End）
- Tavern_Q22_Entry 的选项[1] 直指旁白 Tavern_Q22_Hand_No（短路后分支直达 Tavern_Q22_End）
- Tavern_Ruth_Entry 的选项[2] 直指旁白 Tavern_R_Ob_No（短路后分支直达 Tavern_R_Converge）
- Tavern_Ruth_Entry 的选项[2] 直指旁白 Tavern_R_Ob_OK（短路后分支直达 Tavern_R_Converge）
- Warehouse_Encounter 的选项[0] 直指旁白 Warehouse_FightWin（短路后分支直达 Warehouse_Tarp）
- Warehouse_Encounter 的选项[1] 直指旁白 Warehouse_Sneak_OK（短路后分支直达 Warehouse_Tarp）
- Warehouse_Encounter 的选项[2] 直指旁白 Warehouse_Per_OK（短路后分支直达 Warehouse_Tarp）
- Warehouse_Entry 的选项[0] 直指旁白 Warehouse_NoEmblem（短路后分支直达 Warehouse_Encounter）
- Warehouse_Faint 被多路引用（3 处汇入）：Warehouse_Encounter:Choices[0].DefeatNodeId, Warehouse_SneakFail:Choices[0].DefeatNodeId, Warehouse_PerFail:Choices[0].DefeatNodeId
- Warehouse_FightWin 被多路引用（6 处汇入）：Warehouse_Encounter:Choices[0].VictoryNodeId, Warehouse_Encounter:Choices[0].SuccessNodeId, Warehouse_SneakFail:Choices[0].VictoryNodeId, Warehouse_SneakFail:Choices[0].SuccessNodeId, Warehouse_PerFail:Choices[0].VictoryNodeId, Warehouse_PerFail:Choices[0].SuccessNodeId
- Warehouse_PerFail 的选项[0] 直指旁白 Warehouse_FightWin（短路后分支直达 Warehouse_Tarp）
- Warehouse_SneakFail 的选项[0] 直指旁白 Warehouse_FightWin（短路后分支直达 Warehouse_Tarp）
- Warehouse_Tarp 的选项[0] 直指旁白 Warehouse_Tarp_No（短路后分支直达 Warehouse_ChapterEnd）

## 附：剥离前入口可达性基线

- Dock_Entry：可达节点 18 个，命中收尾 [Dock_Leave_End]
- Dock_MG_Entry：可达节点 10 个，命中收尾 [无]
- Dock_Q11_Entry：可达节点 6 个，命中收尾 [无]
- Home_Entry：可达节点 16 个，命中收尾 [无]
- Prologue_Entry：可达节点 10 个，命中收尾 [无]
- Tavern_Entry：可达节点 38 个，命中收尾 [Tavern_Leave_Home]
- Tavern_Q13_Watch：可达节点 23 个，命中收尾 [Tavern_Leave_Home]
- Tavern_Q22_Entry：可达节点 7 个，命中收尾 [Tavern_Leave_Home]
- Tavern_Ruth_Entry：可达节点 15 个，命中收尾 [Tavern_Leave_Home]
- Warehouse_Entry：可达节点 15 个，命中收尾 [Warehouse_ChapterEnd]

## 设计缺口提示（供步骤 2/4 决策）

- 第一章节五区域共用场景表行 S1-1；旁白表若严格按 FILSceneRow 行名归类，五区域旁白将全部塞进 S1-1 一次性播完。
- 建议：旁白表 SceneId 列改用**区域键**（Prologue/Dock/Tavern/Home/Warehouse），RequestSceneNarrations 接受区域键；
  当前唯一自动触发时机 = 关卡加载（序幕开场）；码头/酒馆/住所/仓库的旁白需区域触发器或剧情推进点调用后才播放。