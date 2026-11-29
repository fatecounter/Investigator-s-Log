# -*- coding: utf-8 -*-
"""修补恢复遗漏：Home_Paste_No 的 NextNodeId 指回 Home_Exit（两者都曾被剥离，互为前后继）。

用法：python Tools/fix_home_paste_no.py
"""
import io
import json
import os

ROOT = r"E:\Unreal Engine\demo\Investigator_s_Log\Investigator_s_Log"
JSON_PATH = os.path.join(ROOT, "Content", "Data", "Dialogue", "DT_Dialogue_Chapter1_Source.json")


def main():
    with io.open(JSON_PATH, "r", encoding="utf-8-sig") as f:
        rows = json.load(f)

    fixed = False
    for r in rows:
        if r.get("Name") == "Home_Paste_No":
            if r.get("NextNodeId") != "Home_Exit":
                r["NextNodeId"] = "Home_Exit"
                fixed = True
            break

    if fixed:
        with io.open(JSON_PATH, "w", encoding="utf-8-sig", newline="\n") as f:
            json.dump(rows, f, ensure_ascii=False, indent=2)
        print("FIXED Home_Paste_No.NextNodeId = Home_Exit")
    else:
        print("ALREADY_OK")


if __name__ == "__main__":
    main()