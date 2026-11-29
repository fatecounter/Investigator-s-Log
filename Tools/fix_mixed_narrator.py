# -*- coding: utf-8 -*-
"""修正对话 JSON：① 把可剥离旁白节点中内嵌的 NPC 台词拆成独立人物节点；
② 重构序幕转场：船夫说完最后一句后进入转场节点（黑屏传送到码头）。

只读源为 UTF-8-sig（带 BOM），写回保留 BOM。运行：python Tools\fix_mixed_narrator.py
"""
import io
import json
import os

ROOT = r"E:\Unreal Engine\demo\Investigator_s_Log\Investigator_s_Log"
DIALOGUE_JSON = os.path.join(ROOT, "Content", "Data", "Dialogue", "DT_Dialogue_Chapter1_Source.json")
LOG_PATH = os.path.join(ROOT, "Tools", "fix_mixed_narrator_log.txt")

SCENE = "S1-1"


def load_rows(path):
    with io.open(path, "r", encoding="utf-8-sig") as f:
        data = json.load(f)
    if not isinstance(data, list):
        raise SystemExit("expected top-level list")
    return data


def find_row(rows, name):
    for i, r in enumerate(rows):
        if r.get("Name") == name:
            return i, r
    return -1, None


def main():
    rows = load_rows(DIALOGUE_JSON)
    log = []

    # ---------- 1) 序幕转场重构：船夫台词节点 + 转场节点 ----------
    idx, leave = find_row(rows, "Prologue_Leave")
    if leave is None:
        raise SystemExit("Prologue_Leave not found")
    # 船夫最后一句（人物台词，不含旁白与码头描写）
    leave["SpeakerId"] = "Ferryman"
    leave["Text"] = "（不再多说，匆匆解缆）祝你好运。别在夜里去海边。"
    leave["NextNodeId"] = "Prologue_ToDock"
    # 转场副作用从台词节点移到「汽船消失在雾里」节点：玩家读完船夫的话、点击推进后才黑屏传送
    leave.pop("TeleportTargetTag", None)
    log.append("REWRITE Prologue_Leave -> Ferryman 台词，NextNodeId=Prologue_ToDock，移除 TeleportTargetTag")

    to_dock = {
        "Name": "Prologue_ToDock",
        "SpeakerId": "Narrator",
        "Text": "汽船消失在雾里。",
        "NextNodeId": "",
        "SceneId": SCENE,
        "TeleportTargetTag": "Teleport_Dock",
    }
    rows.insert(idx + 1, to_dock)
    log.append("ADD Prologue_ToDock（Narrator，转场节点 Teleport_Dock，收尾）")

    # ---------- 2) 可剥离旁白中的 NPC 直接台词拆出 ----------
    # 2.1 Prologue_SpyNo：旁白 + 船夫台词
    idx, spy_no = find_row(rows, "Prologue_SpyNo")
    if spy_no is not None:
        spy_no["Text"] = "什么也看不清。"
        spy_no["NextNodeId"] = "Prologue_SpyNo_Say"
        rows.insert(idx + 1, {
            "Name": "Prologue_SpyNo_Say",
            "SpeakerId": "Ferryman",
            "Text": "（像是知道你在找什么，主动开口）别盯着看。",
            "NextNodeId": "Prologue_Converge",
            "SceneId": SCENE,
        })
        log.append("SPLIT Prologue_SpyNo -> 旁白(可剥离) + Prologue_SpyNo_Say(Ferryman)")

    # 2.2 Dock_F_Ob_No：旁白 + 工头台词
    idx, ob_no = find_row(rows, "Dock_F_Ob_No")
    if ob_no is not None:
        ob_no["Text"] = "没看出什么特别的。"
        ob_no["NextNodeId"] = "Dock_F_Ob_No_Say"
        rows.insert(idx + 1, {
            "Name": "Dock_F_Ob_No_Say",
            "SpeakerId": "Foreman",
            "Text": "（被你看得不自在）看什么？……又是来找人的吧。",
            "NextNodeId": "Dock_F_Converge",
            "SceneId": SCENE,
        })
        log.append("SPLIT Dock_F_Ob_No -> 旁白(可剥离) + Dock_F_Ob_No_Say(Foreman)")

    # 2.3 Tavern_D_Ob_OK：旁白 + 多丽丝台词
    idx, d_ob_ok = find_row(rows, "Tavern_D_Ob_OK")
    if d_ob_ok is not None:
        d_ob_ok["Text"] = "墙角坐着一个壮汉，一直没抬头，像在等什么人。"
        d_ob_ok["NextNodeId"] = "Tavern_D_Ob_OK_Say"
        rows.insert(idx + 1, {
            "Name": "Tavern_D_Ob_OK_Say",
            "SpeakerId": "Doris",
            "Text": "（顺着你的目光，压低声音）别盯着他看。",
            "NextNodeId": "Tavern_D_Converge",
            "SceneId": SCENE,
        })
        log.append("SPLIT Tavern_D_Ob_OK -> 旁白(可剥离) + Tavern_D_Ob_OK_Say(Doris)")

    # 2.4 Warehouse_FightWin：旁白 + 玛格丽特台词
    idx, fight_win = find_row(rows, "Warehouse_FightWin")
    if fight_win is not None:
        fight_win["Text"] = "两个打手瘫倒在货箱之间。"
        fight_win["NextNodeId"] = "Warehouse_FightWin_Say"
        rows.insert(idx + 1, {
            "Name": "Warehouse_FightWin_Say",
            "SpeakerId": "Margaret",
            "Text": "（抹了把军刀）走，趁他们没喊人。",
            "NextNodeId": "Warehouse_Tarp",
            "SceneId": SCENE,
        })
        log.append("SPLIT Warehouse_FightWin -> 旁白(可剥离) + Warehouse_FightWin_Say(Margaret)")

    # 2.5 Warehouse_Faint：旁白 + 玛格丽特台词 + 露丝台词
    idx, faint = find_row(rows, "Warehouse_Faint")
    if faint is not None:
        faint["Text"] = ("油灯在眼前晃成一片，后脑一沉，世界黑了下去。……你从地上醒来，后脑钝痛，"
                         "油灯已经熄了，天边泛着灰白。玛格丽特蹲在你身边，正把你搭在木箱上的胳膊挪开。露丝蹲在门口望风。")
        faint["NextNodeId"] = "Warehouse_Faint_Say1"
        rows.insert(idx + 1, {
            "Name": "Warehouse_Faint_Say1",
            "SpeakerId": "Margaret",
            "Text": "（见你睁眼，松了口气）醒了？你晕了整整半夜。",
            "NextNodeId": "Warehouse_Faint_Say2",
            "SceneId": SCENE,
        })
        rows.insert(idx + 2, {
            "Name": "Warehouse_Faint_Say2",
            "SpeakerId": "Ruth",
            "Text": "（压低声音）天快亮了，东西我们只翻了一半。",
            "NextNodeId": "Warehouse_Tarp",
            "SceneId": SCENE,
        })
        log.append("SPLIT Warehouse_Faint -> 旁白(可剥离) + Warehouse_Faint_Say1(Margaret) + Warehouse_Faint_Say2(Ruth)")

    # ---------- 3) 写回 + 引用校验 ----------
    with io.open(DIALOGUE_JSON, "w", encoding="utf-8-sig", newline="\n") as f:
        json.dump(rows, f, ensure_ascii=False, indent=2)

    ids = [r.get("Name") for r in rows if r.get("Name")]
    idset = set(ids)


    def walk_refs(obj, prefix=""):
        if isinstance(obj, dict):
            for k, v in obj.items():
                p = (prefix + "." + k) if prefix else k
                if isinstance(v, str) and k.endswith("NodeId") and v:
                    yield p, v
                else:
                    for it in walk_refs(v, p):
                        yield it
        elif isinstance(obj, list):
            for i, v in enumerate(obj):
                for it in walk_refs(v, "%s[%d]" % (prefix, i)):
                    yield it


    dangling = []
    for r in rows:
        for field, target in walk_refs(r):
            if target not in idset:
                dangling.append("%s:%s -> %s" % (r.get("Name"), field, target))

    log.append("")
    log.append("NODE_COUNT_AFTER: %d" % len(rows))
    log.append("DANGLING_REFS: %d" % len(dangling))
    for d in dangling:
        log.append("  " + d)

    with io.open(LOG_PATH, "w", encoding="utf-8") as f:
        f.write("\n".join(log))

    print("NODE_COUNT:", len(rows))
    print("DANGLING:", len(dangling))
    print("LOG:", LOG_PATH)


if __name__ == "__main__":
    main()