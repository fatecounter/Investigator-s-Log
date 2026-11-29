# 旁白短路剥离差异报告（自动生成）

- 剥离前节点数：120
- 剥离后节点数：90
- 删除节点数：30
- 改写引用数：42

## 被删除的旁白节点（文本已存入 DT_SceneNarrations_Source.csv）

| NodeId | 区域 | 文本（前40字） |
|---|---|---|
| Prologue_SpyOK | Prologue | 雾里有人影一闪，再定睛只剩白茫。船夫顺着你的目光看去，脸色一僵。 |
| Prologue_SpyNo | Prologue | 什么也看不清。 |
| Dock_F_Ob_OK | Dock | 你注意到工头袖口沾着黑灰，像去过废仓库。他没察觉你盯着看。 |
| Dock_F_Ob_No | Dock | 没看出什么特别的。 |
| Dock_Q11_Calm_No | Dock | 他抱住头，不再说话。 |
| Dock_Q11_Cycle_No | Dock | 他浑身发抖，口齿不清。 |
| Dock_MG_Psych_OK | Dock | 你判断她暂时没有敌意，只是戒备惯了。 |
| Dock_MG_Psych_No | Dock | 难以判断她的来意，你绷紧了神经。 |
| Dock_Workers_No | Dock | 工人们见你靠近，纷纷散开，不肯多说。 |
| Tavern_D_Ob_OK | Tavern | 墙角坐着一个壮汉，一直没抬头，像在等什么人。 |
| Tavern_D_Ob_No | Tavern | 没看出什么。 |
| Tavern_Psych_OK | Tavern | 她手指绞着抹布，确有难言之隐。 |
| Tavern_Psych_No | Tavern | 看不出什么。 |
| Tavern_Q13_Question_OK | Tavern | 他慌乱间露出马脚，你逼问出他今晚要去码头仓库「接新人」。他丢下酒钱夺门而逃。 |
| Tavern_Q13_Win | Tavern | 流氓捂着头跌跌撞撞逃出门去。酒馆里死一般安静，多丽丝默默递来一块干净的布。 |
| Tavern_Q13_Faint | Tavern | 眼前一黑。醒来时你躺在酒馆后巷，浑身酒气，头还在嗡嗡作响——他们把你扔了出来。多 |
| Tavern_R_Ob_OK | Tavern | 她眼睛红肿，显然哭过，却把相机攥得死紧。 |
| Tavern_R_Ob_No | Tavern | 没看出什么。 |
| Tavern_Q22_Editor_No | Tavern | 主编矢口否认，把你往外赶。 |
| Tavern_Q22_Hand_No | Tavern | 翻遍了存档间，无果。 |
| Home_Trash_No | Home | 碎信被风吹散，你只拼出「别找我」三个字。 |
| Home_Paste_No | Home | 只拼出「海里有……」。 |
| Home_Exit | Home | 线索都指向海边的老教堂。玛格丽特在码头尽头等着——工头袖口的黑灰、老水手的黑船、 |
| Warehouse_NoEmblem | Warehouse | 纹章被污物遮住，看不真切。 |
| Warehouse_Sneak_OK | Warehouse | 三人贴着货箱无声通过，避开了打手的视线。露丝攥着相机，大气都不敢出。 |
| Warehouse_Per_OK | Warehouse | 打手将信将疑，侧身让开一条路。（他盯着你们走过，手始终按在棍棒上） |
| Warehouse_FightWin | Warehouse | 两个打手瘫倒在货箱之间。 |
| Warehouse_Faint | Warehouse | 油灯在眼前晃成一片，后脑一沉，世界黑了下去。……你从地上醒来，后脑钝痛，油灯已经 |
| Warehouse_Tarp_No | Warehouse | 帆布下的轮廓一闪而过，油布滑腻腻的。你缩回了手——有些东西，不看比看更安全。 |
| Dock_Leave_End | Dock | 码头上能打听的都打听到了。海雾酒馆的招牌在雾中闪着微光——内森失踪前最后一晚，就 |

## 引用改写清单

| 引用者 | 字段 | 旧指向 | 新指向 |
|---|---|---|---|
| Prologue_Entry | Choices[2].SuccessNodeId | Prologue_SpyOK | Prologue_Converge |
| Prologue_Entry | Choices[2].FailureNodeId | Prologue_SpyNo | Prologue_SpyNo_Say |
| Dock_Entry | Choices[2].SuccessNodeId | Dock_F_Ob_OK | Dock_F_Converge |
| Dock_Entry | Choices[2].FailureNodeId | Dock_F_Ob_No | Dock_F_Ob_No_Say |
| Dock_Hub | Choices[0].FailureNodeId | Dock_Workers_No | Dock_Hub |
| Dock_Hub | Choices[1].SuccessNodeId | Dock_Leave_End | (对话收尾) |
| Dock_Q11_Entry | Choices[0].FailureNodeId | Dock_Q11_Calm_No | Dock_Q11_End |
| Dock_Q11_Entry | Choices[1].FailureNodeId | Dock_Q11_Cycle_No | Dock_Q11_End |
| Dock_MG_Entry | Choices[2].SuccessNodeId | Dock_MG_Psych_OK | Dock_MG_Converge |
| Dock_MG_Entry | Choices[2].FailureNodeId | Dock_MG_Psych_No | Dock_MG_Converge |
| Tavern_Entry | Choices[2].SuccessNodeId | Tavern_D_Ob_OK | Tavern_D_Ob_OK_Say |
| Tavern_Entry | Choices[2].FailureNodeId | Tavern_D_Ob_No | Tavern_D_Converge |
| Tavern_D_Converge | Choices[2].SuccessNodeId | Tavern_Psych_OK | Tavern_Warn |
| Tavern_D_Converge | Choices[2].FailureNodeId | Tavern_Psych_No | Tavern_Warn |
| Tavern_Q13_Watch | Choices[1].SuccessNodeId | Tavern_Q13_Question_OK | Tavern_Q13_End |
| Tavern_Q13_Caught | Choices[0].VictoryNodeId | Tavern_Q13_Win | Tavern_Q13_End |
| Tavern_Q13_Caught | Choices[0].DefeatNodeId | Tavern_Q13_Faint | Tavern_Q13_End |
| Tavern_Q13_Caught | Choices[0].SuccessNodeId | Tavern_Q13_Win | Tavern_Q13_End |
| Tavern_Ruth_Entry | Choices[2].SuccessNodeId | Tavern_R_Ob_OK | Tavern_R_Converge |
| Tavern_Ruth_Entry | Choices[2].FailureNodeId | Tavern_R_Ob_No | Tavern_R_Converge |
| Tavern_Q22_Entry | Choices[0].FailureNodeId | Tavern_Q22_Editor_No | Tavern_Q22_End |
| Tavern_Q22_Entry | Choices[1].FailureNodeId | Tavern_Q22_Hand_No | Tavern_Q22_End |
| Home_Search | Choices[1].FailureNodeId | Home_Trash_No | Home_Search |
| Home_FollowUp | Choices[1].FailureNodeId | Home_Paste_No | (对话收尾) |
| Home_F1 | NextNodeId | Home_Exit | (对话收尾) |
| Home_Paste_OK | NextNodeId | Home_Exit | (对话收尾) |
| Home_Paste_No | NextNodeId | Home_Exit | (对话收尾) |
| Home_Odd_OK | NextNodeId | Home_Exit | (对话收尾) |
| Home_Odd_No | NextNodeId | Home_Exit | (对话收尾) |
| Warehouse_Entry | Choices[0].FailureNodeId | Warehouse_NoEmblem | Warehouse_Encounter |
| Warehouse_Encounter | Choices[0].VictoryNodeId | Warehouse_FightWin | Warehouse_FightWin_Say |
| Warehouse_Encounter | Choices[0].DefeatNodeId | Warehouse_Faint | Warehouse_Faint_Say1 |
| Warehouse_Encounter | Choices[0].SuccessNodeId | Warehouse_FightWin | Warehouse_FightWin_Say |
| Warehouse_Encounter | Choices[1].SuccessNodeId | Warehouse_Sneak_OK | Warehouse_Tarp |
| Warehouse_Encounter | Choices[2].SuccessNodeId | Warehouse_Per_OK | Warehouse_Tarp |
| Warehouse_SneakFail | Choices[0].VictoryNodeId | Warehouse_FightWin | Warehouse_FightWin_Say |
| Warehouse_SneakFail | Choices[0].DefeatNodeId | Warehouse_Faint | Warehouse_Faint_Say1 |
| Warehouse_SneakFail | Choices[0].SuccessNodeId | Warehouse_FightWin | Warehouse_FightWin_Say |
| Warehouse_PerFail | Choices[0].VictoryNodeId | Warehouse_FightWin | Warehouse_FightWin_Say |
| Warehouse_PerFail | Choices[0].DefeatNodeId | Warehouse_Faint | Warehouse_Faint_Say1 |
| Warehouse_PerFail | Choices[0].SuccessNodeId | Warehouse_FightWin | Warehouse_FightWin_Say |
| Warehouse_Tarp | Choices[0].FailureNodeId | Warehouse_Tarp_No | Warehouse_ChapterEnd |