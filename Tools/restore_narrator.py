# -*- coding: utf-8 -*-
"""把此前被误剥离的「检定/支线结果旁白」恢复回对话链。

依据：
- Tools/strip_narrator_diff.md       剥离线时留下的「引用改写表」（旧指向 -> 新指向）
- Tools/stripped_narrator_texts.json 被删节点的原文备份（nodeId -> text）

兼容旁白/台词拆分后的 _Say 变体（选项可能已迁移到 _Say 节点上）。
幂等：已存在的节点不重建，但引用仍会尝试回改。
用法：python Tools/restore_narrator.py
"""
import io
import json
import os
import re

ROOT = r"E:\Unreal Engine\demo\Investigator_s_Log\Investigator_s_Log"
JSON_PATH = os.path.join(ROOT, "Content", "Data", "Dialogue", "DT_Dialogue_Chapter1_Source.json")
DIFF_PATH = os.path.join(ROOT, "Tools", "strip_narrator_diff.md")
TEXTS_PATH = os.path.join(ROOT, "Tools", "stripped_narrator_texts.json")
UNMATCHED_PATH = os.path.join(ROOT, "Tools", "restore_unmatched.txt")

EMPTY_MARK = "(对话收尾)"


def load_rows():
    with io.open(JSON_PATH, "r", encoding="utf-8-sig") as f:
        rows = json.load(f)
    if not isinstance(rows, list):
        raise SystemExit("expected top-level list")
    return rows


def node_name(row):
    for k in ("Name", "NodeId", "ID", "name", "RowName"):
        v = row.get(k)
        if isinstance(v, str) and v:
            return v
    return ""


def parse_diff(path):
    """解析差异报告：返回 (refs, deleted_nodes)。refs: [(owner, field, old, new)]"""
    refs = []
    deleted = []
    section = ""
    with io.open(path, "r", encoding="utf-8") as f:
        for raw in f:
            line = raw.rstrip("\n")
            if line.startswith("## "):
                section = line
                continue
            if not line.startswith("|"):
                continue
            cells = [c.strip() for c in line.strip().strip("|").split("|")]
            if len(cells) < 2:
                continue
            if cells[0] in ("NodeId", "引用者"):
                continue
            if all(set(c) <= set("-: ") for c in cells if c):
                continue
            if "被删除" in section:
                deleted.append(cells[0])
            elif "引用改写" in section and len(cells) == 4:
                owner, field, old, new = cells
                refs.append((owner, field, old, "" if new == EMPTY_MARK else new))
    return refs, deleted


def candidate_nodes(by_name, owner):
    """拆分可能把字段迁移到 _Say/_Say1/_Say2/_After 变体上，按序尝试。"""
    for cand in (owner, owner + "_Say", owner + "_Say1", owner + "_Say2", owner + "_After"):
        node = by_name.get(cand)
        if node is not None:
            yield cand, node


def get_slot(node, field):
    """定位可写位置：返回 (container, key)；找不到返回 (None, None)。"""
    m = re.match(r"^Choices\[(\d+)\]\.(\w+)$", field)
    if m:
        idx, key = int(m.group(1)), m.group(2)
        choices = node.get("Choices") or []
        if idx < len(choices) and key in choices[idx]:
            return choices[idx], key
        return None, None
    if field in node:
        return node, field
    return None, None


def main():
    rows = load_rows()
    by_name = {node_name(r): r for r in rows if node_name(r)}

    with io.open(TEXTS_PATH, "r", encoding="utf-8") as f:
        texts = json.load(f)

    refs, deleted = parse_diff(DIFF_PATH)
    print("PARSED_REFS:", len(refs), "DELETED:", len(deleted))

    # 1) 回改引用：new -> old（先改引用，节点插入顺序不影响结果）
    fixed = 0
    unmatched = []
    for owner, field, old, new in refs:
        done = False
        for cand_name, node in candidate_nodes(by_name, owner):
            container, key = get_slot(node, field)
            if container is None:
                continue
            if container.get(key, None) == new:
                container[key] = old
                fixed += 1
                done = True
                break
        if not done:
            unmatched.append("%s | %s | old=%s new=%s" % (owner, field, old, new))

    # 2) 重建被删节点（后继 = 该节点作为「旧指向」时对应的「新指向」）
    succ_map = {}
    for owner, field, old, new in refs:
        succ_map.setdefault(old, new)

    restored = []
    for nid in deleted:
        if nid in by_name:
            continue
        node = {
            "Name": nid,
            "SpeakerId": "Narrator",
            "Text": texts.get(nid, ""),
            "NextNodeId": succ_map.get(nid, ""),
            "SceneId": "S1-1",
        }
        rows.append(node)
        by_name[nid] = node
        restored.append(nid)

    with io.open(JSON_PATH, "w", encoding="utf-8-sig", newline="\n") as f:
        json.dump(rows, f, ensure_ascii=False, indent=2)

    with io.open(UNMATCHED_PATH, "w", encoding="utf-8") as f:
        f.write("\n".join(unmatched) if unmatched else "(none)")

    print("REF_FIXED:", fixed, "UNMATCHED:", len(unmatched))
    print("RESTORED:", len(restored))
    print("NODE_COUNT:", len(rows))


if __name__ == "__main__":
    main()