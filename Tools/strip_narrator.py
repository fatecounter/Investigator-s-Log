# -*- coding: utf-8 -*-
"""把可剥离的氛围旁白从对话链中短路移除。

顺序：重算可剥离清单 -> 先导出旁白 CSV（文本不丢）-> 改引用 -> 删节点 -> 写差异报告。
JSON 带 BOM：读取与写回均用 utf-8-sig。
用法：python Tools/strip_narrator.py
"""
import csv
import io
import json
import os

ROOT = r"E:\Unreal Engine\demo\Investigator_s_Log\Investigator_s_Log"
JSON_PATH = os.path.join(ROOT, "Content", "Data", "Dialogue", "DT_Dialogue_Chapter1_Source.json")
CSV_PATH = os.path.join(ROOT, "Content", "Data", "DT_SceneNarrations_Source.csv")
DIFF_PATH = os.path.join(ROOT, "Tools", "strip_narrator_diff.md")
STRIPPED_TEXTS_PATH = os.path.join(ROOT, "Tools", "stripped_narrator_texts.json")

# 序幕旁白用场景表行名（GameMode BeginPlay 自动播放）；其余区域用区域键，待传送/触发器调用
SCENE_ID_FOR_PROLOGUE = "S1-1"

ENTRY_WHITELIST = {
    "Prologue_Entry", "Dock_Entry", "Dock_Q11_Entry", "Dock_MG_Entry",
    "Tavern_Entry", "Tavern_Q13_Watch", "Tavern_Ruth_Entry", "Tavern_Q22_Entry",
    "Home_Entry", "Warehouse_Entry",
}
PREFIX_REGION = [
    ("Prologue_", "Prologue"),
    ("Dock_", "Dock"),
    ("Tavern_", "Tavern"),
    ("Home_", "Home"),
    ("Warehouse_", "Warehouse"),
]


def load_rows(path):
    with io.open(path, "r", encoding="utf-8-sig") as f:
        data = json.load(f)
    if not isinstance(data, list):
        raise SystemExit("expected top-level list")
    return data


def node_name(row):
    for k in ("Name", "NodeId", "ID", "name", "RowName"):
        v = row.get(k)
        if isinstance(v, str) and v:
            return v
    return ""


def text_of(row):
    v = row.get("Text")
    if isinstance(v, str):
        return v
    if isinstance(v, dict):
        for k in ("CultureInvariantString", "SourceString", "LocalizedString"):
            if isinstance(v.get(k), str):
                return v[k]
        for x in v.values():
            if isinstance(x, str):
                return x
    return ""


def side_effects(row):
    hits = []
    grants = row.get("GrantClues") or []
    if isinstance(grants, list) and len(grants) > 0:
        hits.append("GrantClues")
    if isinstance(row.get("SanDelta"), int) and row.get("SanDelta") != 0:
        hits.append("SanDelta")
    if isinstance(row.get("HpDelta"), int) and row.get("HpDelta") != 0:
        hits.append("HpDelta")
    if isinstance(row.get("SetFlag"), str) and row.get("SetFlag"):
        hits.append("SetFlag")
    if isinstance(row.get("GrantSkillPoints"), int) and row.get("GrantSkillPoints") != 0:
        hits.append("GrantSkillPoints")
    if row.get("bIsCheckpoint"):
        hits.append("bIsCheckpoint")
    choices = row.get("Choices") or []
    if isinstance(choices, list) and len(choices) > 0:
        hits.append("Choices")
    if row.get("bTriggerCombat"):
        hits.append("bTriggerCombat")
    for f in ("CombatEncounterId", "VictoryNodeId", "DefeatNodeId",
              "TeleportTargetTag", "DespawnActorTag", "NextLevelName"):
        v = row.get(f)
        if isinstance(v, str) and v:
            hits.append(f)
    return hits


def region_of(name):
    for prefix, region in PREFIX_REGION:
        if name.startswith(prefix):
            return region
    return "Misc"


def main():
    rows = load_rows(JSON_PATH)
    rows_map = {node_name(r): r for r in rows if node_name(r)}

    # 依步骤 1 同一套规则重算可剥离清单（不依赖手工抄写）
    strippable = []
    for row in rows:
        if row.get("SpeakerId") != "Narrator":
            continue
        nid = node_name(row)
        if nid in ENTRY_WHITELIST:
            continue
        if side_effects(row):
            continue
        strippable.append(nid)

    if not strippable:
        print("NOTHING_TO_STRIP")
        print("NODE_COUNT:", len(rows))
        return

    # 1) 删除前先导出旁白 CSV（保证文本不丢）
    order_counter = {}
    csv_rows = []
    stripped_texts = {}
    for nid in strippable:
        row = rows_map[nid]
        region = region_of(nid)
        scene_id = SCENE_ID_FOR_PROLOGUE if region == "Prologue" else region
        order_counter[scene_id] = order_counter.get(scene_id, 0) + 1
        order = order_counter[scene_id]
        text = text_of(row)
        stripped_texts[nid] = text
        csv_rows.append({
            "Name": "Narr_%s_%02d" % (scene_id, order),
            "SceneId": scene_id,
            "Order": order,
            "Text": text,
            "HoldSecondsOverride": 0,
            "bSkippable": "True",
        })
    with io.open(CSV_PATH, "w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(
            f, fieldnames=["Name", "SceneId", "Order", "Text", "HoldSecondsOverride", "bSkippable"])
        writer.writeheader()
        writer.writerows(csv_rows)

    # 2) 先改引用：所有指向可剥离节点的 NodeId 字段统一改指其最终非旁白后继
    strip_set = set(strippable)

    def resolve(nid, seen):
        while nid and nid in strip_set:
            if nid in seen:
                raise RuntimeError("cycle detected at " + nid)
            seen.add(nid)
            nid = rows_map[nid].get("NextNodeId") or ""
        return nid

    diff_lines = []

    def rewrite(obj, owner, path):
        if isinstance(obj, dict):
            for k, v in obj.items():
                if isinstance(v, str) and k.endswith("NodeId") and v and v in strip_set:
                    new_v = resolve(v, set())
                    diff_lines.append("| %s | %s | %s | %s |" % (
                        owner, (path + "." + k) if path else k, v, new_v if new_v else "(对话收尾)"))
                    obj[k] = new_v
                else:
                    rewrite(v, owner, (path + "." + k) if path else k)
        elif isinstance(obj, list):
            for i, item in enumerate(obj):
                rewrite(item, owner, "%s[%d]" % (path, i))

    for row in rows:
        rewrite(row, node_name(row), "")

    # 3) 后删节点并写回（保留 BOM）
    kept = [r for r in rows if node_name(r) not in strip_set]
    with io.open(JSON_PATH, "w", encoding="utf-8-sig", newline="\n") as f:
        json.dump(kept, f, ensure_ascii=False, indent=2)

    # 4) 保存被删文本（供校验脚本核对「文本不丢」）与差异报告
    with io.open(STRIPPED_TEXTS_PATH, "w", encoding="utf-8") as f:
        json.dump(stripped_texts, f, ensure_ascii=False, indent=2)

    report = []
    report.append("# 旁白短路剥离差异报告（自动生成）\n")
    report.append("- 剥离前节点数：%d" % len(rows))
    report.append("- 剥离后节点数：%d" % len(kept))
    report.append("- 删除节点数：%d" % len(strippable))
    report.append("- 改写引用数：%d" % len(diff_lines))
    report.append("")
    report.append("## 被删除的旁白节点（文本已存入 DT_SceneNarrations_Source.csv）\n")
    report.append("| NodeId | 区域 | 文本（前40字） |")
    report.append("|---|---|---|")
    for nid in strippable:
        text = stripped_texts[nid].replace("\n", " ").replace("|", "／")
        report.append("| %s | %s | %s |" % (nid, region_of(nid), text[:40]))
    report.append("")
    report.append("## 引用改写清单\n")
    report.append("| 引用者 | 字段 | 旧指向 | 新指向 |")
    report.append("|---|---|---|---|")
    report.extend(diff_lines)
    with io.open(DIFF_PATH, "w", encoding="utf-8") as f:
        f.write("\n".join(report))

    print("STRIPPED:", len(strippable))
    print("REWRITTEN_REFS:", len(diff_lines))
    print("NODE_COUNT:", len(rows), "->", len(kept))
    print("CSV:", CSV_PATH)
    print("DIFF:", DIFF_PATH)


if __name__ == "__main__":
    main()