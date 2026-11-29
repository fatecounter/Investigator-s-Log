# -*- coding: utf-8 -*-
"""旁白节点统计与分类（步骤 1：只读分析，不修改任何数据文件）。

用法：python Tools\analyze_narrator.py
产物：Tools\narrator_report.md
"""
import io
import json
import os
from collections import OrderedDict

ROOT = r"E:\Unreal Engine\demo\Investigator_s_Log\Investigator_s_Log"
DIALOGUE_JSON = os.path.join(ROOT, "Content", "Data", "Dialogue", "DT_Dialogue_Chapter1_Source.json")
REPORT_PATH = os.path.join(ROOT, "Tools", "narrator_report.md")

NARRATOR = "Narrator"

# NPC 蓝图 Start Dialogue 直指的入口（强制保留，即使本身是纯旁白）
ENTRY_WHITELIST = {
    "Prologue_Entry", "Dock_Entry", "Dock_Q11_Entry", "Dock_MG_Entry",
    "Tavern_Entry", "Tavern_Q13_Watch", "Tavern_Ruth_Entry", "Tavern_Q22_Entry",
    "Home_Entry", "Warehouse_Entry",
}

# 场景收尾候选（可达性预判目标）
SCENE_END_NODES = ["Dock_Leave_End", "Tavern_Leave_Home", "Warehouse_ChapterEnd"]

# NodeId 前缀 -> 区域键（第一章五区域共用场景表 S1-1，旁白按区域区分播放时机）
PREFIX_REGION = OrderedDict([
    ("Prologue_", "Prologue"),
    ("Dock_", "Dock"),
    ("Tavern_", "Tavern"),
    ("Home_", "Home"),
    ("Warehouse_", "Warehouse"),
])


def load_rows(path):
    """读取对话 JSON，自适应顶层结构，返回 (rows, wrap_info)。"""
    with io.open(path, "r", encoding="utf-8-sig") as f:
        data = json.load(f)
    if isinstance(data, dict) and isinstance(data.get("Rows"), list):
        return data["Rows"], "Rows"
    if isinstance(data, list):
        return data, "list"
    if isinstance(data, dict) and isinstance(data.get("nodes"), list):
        return data["nodes"], "nodes"
    if isinstance(data, dict):
        vals = list(data.values())
        if vals and isinstance(vals[0], dict):
            return vals, "dict_values"
    raise SystemExit("无法识别 JSON 顶层结构: %s" % type(data))


def node_name(row):
    for k in ("Name", "NodeId", "ID", "name", "RowName"):
        v = row.get(k)
        if isinstance(v, str) and v:
            return v
    return ""


def text_of(row):
    """容错取文本（FText 可能是纯字符串或 {CultureInvariantString: ...} 结构）。"""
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


def walk_node_refs(obj, path_prefix=""):
    """递归扫描行内所有「键名以 NodeId 结尾且值为非空字符串」的引用，产出 (字段路径, 目标NodeId)。"""
    if isinstance(obj, dict):
        for k, v in obj.items():
            p = (path_prefix + "." + k) if path_prefix else k
            if isinstance(v, str) and k.endswith("NodeId") and v:
                yield p, v
            else:
                for item in walk_node_refs(v, p):
                    yield item
    elif isinstance(obj, list):
        for i, v in enumerate(obj):
            p = "%s[%d]" % (path_prefix, i)
            for item in walk_node_refs(v, p):
                yield item


def side_effects(row):
    """返回命中的副作用/机制字段名列表；空列表 = 纯氛围旁白。"""
    hits = []
    grants = row.get("GrantClues") or []
    if isinstance(grants, list) and len(grants) > 0:
        hits.append("GrantClues")
    if isinstance(row.get("SanDelta"), int) and row.get("SanDelta") != 0:
        hits.append("SanDelta")
    if isinstance(row.get("HpDelta"), int) and row.get("HpDelta") != 0:
        hits.append("HpDelta")
    set_flag = row.get("SetFlag")
    if isinstance(set_flag, str) and set_flag:
        hits.append("SetFlag")
    if isinstance(row.get("GrantSkillPoints"), int) and row.get("GrantSkillPoints") != 0:
        hits.append("GrantSkillPoints")
    if row.get("bIsCheckpoint"):
        hits.append("bIsCheckpoint")
    choices = row.get("Choices") or []
    if isinstance(choices, list) and len(choices) > 0:
        hits.append("Choices(%d)" % len(choices))
    if row.get("bTriggerCombat"):
        hits.append("bTriggerCombat")
    for f in ("CombatEncounterId", "VictoryNodeId", "DefeatNodeId"):
        v = row.get(f)
        if isinstance(v, str) and v:
            hits.append(f)
    for f in ("TeleportTargetTag", "DespawnActorTag", "NextLevelName"):
        v = row.get(f)
        if isinstance(v, str) and v:
            hits.append(f)
    return hits


def scene_of(node_id):
    for prefix, region in PREFIX_REGION.items():
        if node_id.startswith(prefix):
            return region
    return "Unknown"


def build_reverse_index(rows):
    """{目标NodeId: [(引用者NodeId, 字段路径), ...]}"""
    idx = {}
    for row in rows:
        src = node_name(row)
        for field, target in walk_node_refs(row):
            idx.setdefault(target, []).append((src, field))
    return idx


def classify(rows):
    strippable, kept, entry_kept = [], [], []
    for row in rows:
        if row.get("SpeakerId") != NARRATOR:
            continue
        nid = node_name(row)
        effects = side_effects(row)
        if nid in ENTRY_WHITELIST and not effects:
            entry_kept.append((nid, "入口白名单（NPC 蓝图直指）"))
        elif effects:
            kept.append((nid, "、".join(effects)))
        else:
            strippable.append(nid)
    return strippable, kept, entry_kept


def narrator_chains(rows, strippable_set):
    """识别连续旁白链：A(可剥离) -> B(可剥离) -> ... 通过 NextNodeId 连接。"""
    rows_map = {node_name(r): r for r in rows}
    chains, visited = [], set()
    for nid in strippable_set:
        if nid in visited:
            continue
        prevs = []
        # 找链头：谁引用它 —— 简化处理：若引用者也在可剥离集合中则不是链头
        chain = [nid]
        visited.add(nid)
        cur = rows_map.get(nid)
        while cur is not None:
            nxt = cur.get("NextNodeId")
            if isinstance(nxt, str) and nxt in strippable_set and nxt not in visited:
                chain.append(nxt)
                visited.add(nxt)
                cur = rows_map.get(nxt)
            else:
                break
        if len(chain) > 1:
            chains.append(chain)
    return chains


def forward_refs(row):
    """节点所有出边目标（去空）。"""
    out = []
    for _, target in walk_node_refs(row):
        out.append(target)
    return out


def reachable_from(rows_map, start):
    seen, stack = set(), [start]
    while stack:
        cur = stack.pop()
        if cur in seen or cur not in rows_map:
            continue
        seen.add(cur)
        stack.extend(forward_refs(rows_map[cur]))
    return seen


def main():
    rows, wrap = load_rows(DIALOGUE_JSON)
    rows_map = {node_name(r): r for r in rows if node_name(r)}
    rev = build_reverse_index(rows)
    strippable, kept, entry_kept = classify(rows)
    strippable_set = set(strippable)
    chains = narrator_chains(rows, strippable_set)

    # 建议 Order：按区域分组 + JSON 出现顺序（同区域 Order 递增）
    order_counter = {}
    suggest_order = {}
    for row in rows:
        nid = node_name(row)
        if nid in strippable_set:
            region = scene_of(nid)
            order_counter[region] = order_counter.get(region, 0) + 1
            suggest_order[nid] = order_counter[region]

    # 风险提示
    risks = []
    for nid in strippable:
        row = rows_map[nid]
        refs = rev.get(nid, [])
        nxt = row.get("NextNodeId") or ""
        # 选项数将变为 0：前驱有 Choices 且全部 Success/Failure 都指旁白链
        for src, field in refs:
            src_row = rows_map.get(src, {})
            choices = src_row.get("Choices") or []
            if choices:
                # 该选项后继全在可剥离集合 -> 提示
                for i, c in enumerate(choices):
                    if c.get("SuccessNodeId") == nid or c.get("FailureNodeId") == nid:
                        risks.append("%s 的选项[%d] 直指旁白 %s（短路后分支直达 %s）" % (src, i, nid, nxt or "对话收尾"))
        if nid in ENTRY_WHITELIST:
            risks.append("⚠ %s 是入口白名单且为纯旁白（第一版保留不动，需人工确认文案是否改为入场旁白）" % nid)
        if len(refs) > 1:
            risks.append("%s 被多路引用（%d 处汇入）：%s" % (nid, len(refs), ", ".join("%s:%s" % r for r in refs)))
        if not nxt:
            risks.append("%s 的 NextNodeId 为空（本身是收尾旁白，短路后前驱直接收尾）" % nid)
    for nid in strippable:
        src_refs = rev.get(nid, [])
        for src, field in src_refs:
            src_row = rows_map.get(src, {})
            if (src_row.get("NextNodeId") == nid) and not (src_row.get("Choices") or []):
                pass

    # 可达性预判（剥离前基线）
    reach_lines = []
    for entry in sorted(ENTRY_WHITELIST):
        if entry not in rows_map:
            reach_lines.append("- %s：不存在于 JSON" % entry)
            continue
        seen = reachable_from(rows_map, entry)
        achieved = [e for e in SCENE_END_NODES if e in seen]
        reach_lines.append("- %s：可达节点 %d 个，命中收尾 [%s]" % (entry, len(seen), ", ".join(achieved) if achieved else "无"))

    # 写报告
    lines = []
    lines.append("# 旁白节点统计与分类报告（自动生成，勿手改）\n")
    lines.append("> 数据源：`Content\\Data\\Dialogue\\DT_Dialogue_Chapter1_Source.json`（读取方式：%s，共 %d 节点）\n" % (wrap, len(rows)))
    narrator_total = len(strippable) + len(kept) + len(entry_kept)
    lines.append("## 总览\n")
    lines.append("| 指标 | 数值 |")
    lines.append("|---|---|")
    lines.append("| 总节点数 | %d |" % len(rows))
    lines.append("| Narrator 节点数 | %d |" % narrator_total)
    lines.append("| 可剥离（纯氛围） | %d |" % len(strippable))
    lines.append("| 剧情承载保留 | %d |" % len(kept))
    lines.append("| 入口强制保留 | %d |" % len(entry_kept))
    lines.append("| 连续旁白链 | %d 条 |" % len(chains))
    lines.append("")
    lines.append("## 表 1：可剥离清单（纯氛围旁白）\n")
    lines.append("| NodeId | 区域 | 建议Order | 前驱 | 后继 | 原文（前40字） |")
    lines.append("|---|---|---|---|---|---|")
    for nid in strippable:
        row = rows_map[nid]
        region = scene_of(nid)
        prevs = rev.get(nid, [])
        prev_desc = "; ".join("%s(%s)" % (s, f) for s, f in prevs) if prevs else "（无引用，孤儿？）"
        nxt = row.get("NextNodeId") or "（收尾）"
        text = text_of(row).replace("\n", " ").replace("|", "／")
        lines.append("| %s | %s | %d | %s | %s | %s |" % (
            nid, region, suggest_order.get(nid, 0), prev_desc, nxt, text[:40]))
    lines.append("")
    lines.append("## 表 2：保留清单\n")
    lines.append("| NodeId | 保留原因 |")
    lines.append("|---|---|")
    for nid, why in kept:
        lines.append("| %s | %s |" % (nid, why))
    for nid, why in entry_kept:
        lines.append("| %s | %s |" % (nid, why))
    lines.append("")
    lines.append("## 表 3：连续旁白链（将折叠为单次命中）\n")
    if chains:
        for chain in chains:
            lines.append("- %s" % " → ".join(chain))
    else:
        lines.append("- （无可剥离的连续旁白链）")
    lines.append("")
    lines.append("## 表 4：风险提示\n")
    if risks:
        for r in sorted(set(risks)):
            lines.append("- %s" % r)
    else:
        lines.append("- 无")
    lines.append("")
    lines.append("## 附：剥离前入口可达性基线\n")
    lines.extend(reach_lines)
    lines.append("")
    lines.append("## 设计缺口提示（供步骤 2/4 决策）\n")
    lines.append("- 第一章节五区域共用场景表行 S1-1；旁白表若严格按 FILSceneRow 行名归类，五区域旁白将全部塞进 S1-1 一次性播完。")
    lines.append("- 建议：旁白表 SceneId 列改用**区域键**（Prologue/Dock/Tavern/Home/Warehouse），RequestSceneNarrations 接受区域键；")
    lines.append("  当前唯一自动触发时机 = 关卡加载（序幕开场）；码头/酒馆/住所/仓库的旁白需区域触发器或剧情推进点调用后才播放。")

    os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
    with io.open(REPORT_PATH, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

    print("ROWS:", len(rows))
    print("NARRATOR:", narrator_total, "STRIPPABLE:", len(strippable), "KEPT:", len(kept), "ENTRY_KEPT:", len(entry_kept))
    print("CHAINS:", len(chains))
    print("REPORT:", REPORT_PATH)


if __name__ == "__main__":
    main()