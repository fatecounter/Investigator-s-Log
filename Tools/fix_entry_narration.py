# -*- coding: utf-8 -*-
"""把 Narrator 节点里混合的「环境描写 + NPC 台词」拆分：
环境/动作描写留在原旁白节点，NPC 直接台词拆成独立人物节点。

规则：
- 拆出的台词节点命名 <原Id>_Say（多段为 _Say1/_Say2，尾部附加叙述为 _After）。
- 原节点保留全部机制字段（GrantClues/SanDelta/bIsCheckpoint/NextLevelName 等）。
- 原节点有 Choices 时，Choices 数组整体迁移到「显示台词」的节点上（选项必须与台词同页）。
- 幂等：若 <原Id>_Say / _Say1 已存在则跳过。
- JSON 带 BOM：读写 utf-8-sig。

用法：python Tools/fix_entry_narration.py
"""
import io
import json
import os

ROOT = r"E:\Unreal Engine\demo\Investigator_s_Log\Investigator_s_Log"
JSON_PATH = os.path.join(ROOT, "Content", "Data", "Dialogue", "DT_Dialogue_Chapter1_Source.json")

# nid -> dict(narration, says=[(speaker, text)], move_choices_to=None|index, tail=None)
RULES = {
    "Prologue_Entry": {
        "narration": "夜晚。海上。浓雾。一艘小汽船破开灰白色的海雾靠岸，雾角声从看不见的地方传来，一声比一声远。"
                     "码头上的灯是模糊的黄晕，照不亮三米外的海面。",
        "says": [("Ferryman", "灰港到了。先生/女士，这个季节的雾……不正常。")],
        "move_choices_to": 0,
        "tail": None,
    },
    "Dock_Entry": {
        "narration": "灰港码头。码头工三两成群，都在低声说话，见你走近便停住。"
                     "一个红发高个女人靠在墙边擦一把旧军刀，目光像鹰一样扫过每一个人。",
        "says": [("Foreman", "又是来问失踪的？这个月来了三个了。")],
        "move_choices_to": 0,
        "tail": None,
    },
    "Tavern_Entry": {
        "narration": "海雾酒馆。暖黄、喧闹，壁炉噼啪作响。你一进门，好几个酒客同时抬头，又低下头去。"
                     "墙上贴满了发黄的失踪启事。",
        "says": [("Doris", "喝点什么？……哦，你也来找人。")],
        "move_choices_to": 0,
        "tail": None,
    },
    "Tavern_Q22_Entry": {
        "narration": "《灰港回声》报社。深夜的档案室里，露丝抽出内森的旧档案——里面缺了一页。",
        "says": [("Ruth", "（盯着缺页）有人先我们一步……是那个「船东代理」？")],
        "move_choices_to": 0,
        "tail": None,
    },
    "Home_Entry": {
        "narration": "内森的出租屋。狭小的阁楼，一股潮湿的霉味。单人床、木桌、散乱衣物，窗外是雾中的屋顶。"
                     "露丝一进门就僵在门口。",
        "says": [("Ruth", "（声音发颤）他从来不会不辞而别。这屋子……还跟那天一样。")],
        "move_choices_to": 0,
        "tail": None,
    },
    "Dock_Q11_Calm_OK": {
        "narration": "老水手慢慢平静下来，断断续续说全了——",
        "says": [("OldSailor", "黑船，满月后的潮夜靠岸，卸下来的东西裹在油布里，自己会蠕动。")],
        "move_choices_to": None,
        "tail": None,
    },
    "Dock_Q11_Cycle_OK": {
        "narration": "老水手竖起一根手指——",
        "says": [("OldSailor", "一个月一次。满月，潮最高。")],
        "move_choices_to": None,
        "tail": None,
    },
    "Tavern_Q22_Editor_OK": {
        "narration": "主编承认——",
        "says": [("Editor", "有个自称警局的人来借过档案，再没还回来。")],
        "move_choices_to": None,
        "tail": "他的眼神躲闪，似乎想起了什么又咽了回去。",
    },
    "Tavern_Q22_End": {
        "narration": "报社的线索就到这里。（支线「被撕掉的档案页」完成）",
        "says": [("Ruth", "走，去内森的住处——趁着夜色还没散。")],
        "move_choices_to": None,
        "tail": None,
    },
    "Home_Diary": {
        "narration": "日记写着：「雾里有人影在招手。上个月有个人给我一笔钱，让我去海边的老教堂。"
                     "我不该去，可露丝的病……我得再挣点钱。」",
        "says": [
            ("Player", "有人给他钱，让他去海边的老教堂。"),
            ("Ruth", "老教堂？那地方十年前就封了！是谁……是谁给的钱？"),
        ],
        "move_choices_to": None,
        "tail": None,
    },
    "Home_Photo": {
        "narration": "照片里内森和露丝并肩站着，背面写着「等春天一起去灯塔」。",
        "says": [("Ruth", "（盯着相框，声音哽咽）「等春天一起去灯塔」。他总这么说。")],
        "move_choices_to": None,
        "tail": None,
    },
    "Warehouse_SneakFail": {
        "narration": "你的鞋跟磕在木板上，回声在仓库里荡开。打手猛地回头，抄起家伙扑来——",
        "says": [("Thug", "果然有老鼠！")],
        "move_choices_to": 0,
        "tail": None,
    },
    "Warehouse_Tarp_OK": {
        "narration": "帆布下是黏滑的痕迹，混着鳞片，散发浓烈海腥味。你只觉胃里翻涌。",
        "says": [("Margaret", "（脸色惨白）是它……就是它……")],
        "move_choices_to": None,
        "tail": None,
    },
}


def main():
    with io.open(JSON_PATH, "r", encoding="utf-8-sig") as f:
        rows = json.load(f)
    if not isinstance(rows, list):
        raise SystemExit("expected top-level list")

    by_name = {r.get("Name"): r for r in rows}
    changed = []
    skipped = []

    for nid, rule in RULES.items():
        row = by_name.get(nid)
        if row is None:
            skipped.append((nid, "NOT_FOUND"))
            continue

        says = rule["says"]
        first_say = nid + ("_Say" if len(says) == 1 else "_Say1")
        if first_say in by_name:
            skipped.append((nid, "ALREADY_SPLIT"))
            continue

        scene = row.get("SceneId", "S1-1")
        orig_next = row.get("NextNodeId", "")

        # 构造台词节点（以及尾部附加叙述节点）
        new_nodes = []
        for i, (speaker, text) in enumerate(says):
            node_name = nid + ("_Say" if len(says) == 1 else "_Say%d" % (i + 1))
            new_nodes.append({
                "Name": node_name,
                "SpeakerId": speaker,
                "Text": text,
                "NextNodeId": "",
                "SceneId": scene,
            })

        tail_node = None
        if rule.get("tail"):
            tail_node = {
                "Name": nid + "_After",
                "SpeakerId": "Narrator",
                "Text": rule["tail"],
                "NextNodeId": orig_next,
                "SceneId": scene,
            }

        # 链接：say1 -> say2 -> ... -> tail -> 原后继
        for i in range(len(new_nodes) - 1):
            new_nodes[i]["NextNodeId"] = new_nodes[i + 1]["Name"]
        if tail_node is not None:
            new_nodes[-1]["NextNodeId"] = tail_node["Name"]
        else:
            new_nodes[-1]["NextNodeId"] = orig_next

        # Choices 迁移到显示台词的那一页（选项必须和台词同页）
        move_to = rule.get("move_choices_to")
        if move_to is not None and "Choices" in row:
            new_nodes[move_to]["Choices"] = row.pop("Choices")

        # 改写原节点：环境描写 + 指向第一句台词
        row["Text"] = rule["narration"]
        row["NextNodeId"] = new_nodes[0]["Name"]

        # 插入到原节点之后，保持文件顺序可读
        insert_at = next(i for i, r in enumerate(rows) if r is row) + 1
        block = list(new_nodes) + ([tail_node] if tail_node else [])
        rows[insert_at:insert_at] = block

        changed.append((nid, [n["Name"] for n in block]))

    with io.open(JSON_PATH, "w", encoding="utf-8-sig", newline="\n") as f:
        json.dump(rows, f, ensure_ascii=False, indent=2)

    print("NODE_COUNT:", len(rows))
    print("SPLIT:", len(changed))
    for nid, added in changed:
        print("  ", nid, "->", ", ".join(added))
    if skipped:
        print("SKIPPED:", len(skipped))
        for nid, why in skipped:
            print("  ", nid, why)


if __name__ == "__main__":
    main()