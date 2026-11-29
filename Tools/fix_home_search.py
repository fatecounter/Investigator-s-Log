# -*- coding: utf-8 -*-
"""修复住所探索 Hub 死循环：给 Home_Search 追加「离开阁楼」选项（选中后对话收尾）。

幂等：已存在 Home_Search_Leave 时跳过。JSON 带 BOM，读写均用 utf-8-sig。
用法：python Tools/fix_home_search.py
"""
import io
import json
import os

ROOT = r"E:\Unreal Engine\demo\Investigator_s_Log\Investigator_s_Log"
JSON_PATH = os.path.join(ROOT, "Content", "Data", "Dialogue", "DT_Dialogue_Chapter1_Source.json")


def main():
    with io.open(JSON_PATH, "r", encoding="utf-8-sig") as f:
        rows = json.load(f)
    if not isinstance(rows, list):
        raise SystemExit("expected top-level list")

    target = None
    for r in rows:
        if r.get("Name") == "Home_Search":
            target = r
            break
    if target is None:
        print("HOME_SEARCH_NOT_FOUND")
        return

    choices = target.setdefault("Choices", [])
    if any(c.get("ChoiceId") == "Home_Search_Leave" for c in choices):
        print("ALREADY_FIXED, choices:", len(choices))
        return

    # SuccessNodeId 为空 = 选中后对话收尾（收起 UI、切回探索态）
    choices.append({
        "ChoiceId": "Home_Search_Leave",
        "Text": "（线索都查过了，离开阁楼）",
        "bRequiresCheck": False,
        "SuccessNodeId": "",
        "bConsumeStep": False,
        "bOnceOnly": False,
    })

    with io.open(JSON_PATH, "w", encoding="utf-8-sig", newline="\n") as f:
        json.dump(rows, f, ensure_ascii=False, indent=2)

    print("ADDED Home_Search_Leave, choices now:", len(choices))


if __name__ == "__main__":
    main()