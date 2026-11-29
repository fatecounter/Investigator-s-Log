# -*- coding: utf-8 -*-
"""对话 JSON 全量校验：语法 / 悬空引用 / 环 / 可达性 / 终端一致性 / 文本不丢。

判定口径说明：
- 自环与环降级为 WARN：Dock_Hub / Home_Search 属「探索 Hub 回路」设计（选项进出同一 Hub），
  只要 Hub 存在离开分支（选项后继为空 = 对话收尾）即为合法结构。
- 收尾分支 = 节点无 NextNodeId 且无 Choices，或某选项的 Success/Next 为空字符串。
用法：python Tools\\validate_dialogue.py
"""
import csv
import io
import json
import os
import sys

sys.stdout.reconfigure(encoding="utf-8")

ROOT = r"E:\Unreal Engine\demo\Investigator_s_Log\Investigator_s_Log"
JSON_PATH = os.path.join(ROOT, "Content", "Data", "Dialogue", "DT_Dialogue_Chapter1_Source.json")
CSV_PATH = os.path.join(ROOT, "Content", "Data", "DT_SceneNarrations_Source.csv")
STRIPPED_TEXTS_PATH = os.path.join(ROOT, "Tools", "stripped_narrator_texts.json")

ENTRY_NODES = [
    "Prologue_Entry", "Dock_Entry", "Dock_Q11_Entry", "Dock_MG_Entry",
    "Tavern_Entry", "Tavern_Q13_Watch", "Tavern_Ruth_Entry", "Tavern_Q22_Entry",
    "Home_Entry", "Warehouse_Entry",
]


def node_name(row):
    for k in ("Name", "NodeId", "ID", "name", "RowName"):
        v = row.get(k)
        if isinstance(v, str) and v:
            return v
    return ""


def walk_node_refs(obj):
    """递归产出所有（键名以 NodeId 结尾且值非空字符串）的引用。"""
    if isinstance(obj, dict):
        for k, v in obj.items():
            if isinstance(v, str) and k.endswith("NodeId") and v:
                yield v
            else:
                for it in walk_node_refs(v):
                    yield it
    elif isinstance(obj, list):
        for v in obj:
            for it in walk_node_refs(v):
                yield it


def has_exit_branch(row):
    """节点是否存在「收尾出口」：整体终端，或某选项后继为空（选后对话结束）。"""
    has_next = isinstance(row.get("NextNodeId"), str) and row.get("NextNodeId")
    choices = row.get("Choices") or []
    if not has_next and len(choices) == 0:
        return True
    for c in choices:
        if not c.get("SuccessNodeId") and not c.get("NextNodeId"):
            return True
    return False


def main():
    errors = []
    warnings = []

    # 1) 语法合法
    with io.open(JSON_PATH, "r", encoding="utf-8-sig") as f:
        rows = json.load(f)
    if not isinstance(rows, list):
        errors.append("TOP_NOT_LIST")
        rows = []
    print("SYNTAX_OK: nodes=%d" % len(rows))

    ids = {node_name(r) for r in rows if node_name(r)}
    rows_map = {node_name(r): r for r in rows}

    # 2) 零悬空引用
    dangling = []
    for r in rows:
        for target in walk_node_refs(r):
            if target not in ids:
                dangling.append("%s -> %s" % (node_name(r), target))
    if dangling:
        errors.append("DANGLING(%d)" % len(dangling))
    print("DANGLING:", len(dangling))
    for d in dangling[:10]:
        print("  ", d)

    # 3) 自引用 / 环：仅告警（Hub 探索回路属设计），并统计「有离开出口的 Hub」
    graph = {node_name(r): list(walk_node_refs(r)) for r in rows}
    cycle_hits = set()
    self_refs = set()
    for start in ids:
        stack = [(start, {start})]
        while stack:
            cur, path = stack.pop()
            for nxt in graph.get(cur, []):
                if nxt == cur:
                    self_refs.add(cur)
                if nxt in path:
                    cycle_hits.add("%s -> %s" % (cur, nxt))
                    continue
                stack.append((nxt, path | {nxt}))
    print("SELF_REF:", len(self_refs), "CYCLE_EDGES:", len(cycle_hits))
    for s in sorted(self_refs):
        print("  self:", s, "exit_branch:", has_exit_branch(rows_map[s]))
        if not has_exit_branch(rows_map[s]):
            # 既有 Hub 结构问题（非旁白剥离引入）：玩家在 Hub 内只能反复探索，无离开分支
            warnings.append("DEAD_LOOP(%s) 既有结构：Hub 无离开选项" % s)
    if cycle_hits:
        warnings.append("HUB_CYCLES=%d（Hub 探索回路，属设计）" % len(cycle_hits))

    # 4) 可达性：每个入口 BFS 必须能触及「收尾出口」（终端节点或某选项后继为空）
    reach_fail = []
    for entry in ENTRY_NODES:
        if entry not in rows_map:
            reach_fail.append(entry + " (missing)")
            continue
        seen, stack, reached = set(), [entry], False
        while stack:
            cur = stack.pop()
            if cur in seen:
                continue
            seen.add(cur)
            if cur in rows_map and has_exit_branch(rows_map[cur]):
                reached = True
            for nxt in graph.get(cur, []):
                stack.append(nxt)
        print("REACH %-20s nodes=%-3d exit=%s" % (entry, len(seen), "OK" if reached else "NO_EXIT"))
        if not reached:
            reach_fail.append(entry)
    if reach_fail:
        errors.append("REACH_FAIL(%d)" % len(reach_fail))

    # 5) 结构一致性：有 Choices 的节点若所有选项都无后继且无 NextNodeId，视为终端（合法）
    struct_warn = []
    for r in rows:
        choices = r.get("Choices") or []
        has_next = isinstance(r.get("NextNodeId"), str) and r.get("NextNodeId")
        if choices and not has_next:
            if all((not c.get("SuccessNodeId") and not c.get("NextNodeId")) for c in choices):
                struct_warn.append("%s: all choices dead-end" % node_name(r))
    print("STRUCT_WARN:", len(struct_warn))
    for w in struct_warn[:10]:
        print("  ", w)

    # 6) 文本不丢：被删旁白文本必须仍存在于 CSV 或当前 JSON 节点文本中（恢复回链后属后者）
    json_texts = set()
    for r in rows:
        t = r.get("Text")
        if isinstance(t, str):
            json_texts.add(t.strip())
    csv_texts = set()
    if os.path.exists(CSV_PATH):
        with io.open(CSV_PATH, "r", encoding="utf-8-sig", newline="") as f:
            for row in csv.DictReader(f):
                csv_texts.add((row.get("Text") or "").strip())
    missing = []
    if os.path.exists(STRIPPED_TEXTS_PATH):
        with io.open(STRIPPED_TEXTS_PATH, "r", encoding="utf-8") as f:
            stripped = json.load(f)
        for nid, text in stripped.items():
            t = (text or "").strip()
            if t not in csv_texts and t not in json_texts:
                missing.append(nid)
    else:
        warnings.append("stripped_narrator_texts.json missing")
    if missing:
        errors.append("TEXT_LOST(%d)" % len(missing))
    print("CSV_ROWS:", len(csv_texts), "TEXT_LOST:", len(missing))
    for m in missing[:10]:
        print("  ", m)

    # 7) 汇总
    print("")
    print("RESULT:", "VALID" if not errors else "INVALID")
    for e in errors:
        print("ERROR:", e)
    for w in warnings:
        print("WARN:", w)


if __name__ == "__main__":
    main()