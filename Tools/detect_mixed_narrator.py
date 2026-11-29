# -*- coding: utf-8 -*-
"""检测旁白(Narrator)节点中内嵌的 NPC 台词（只读分析，输出 UTF-8 报告文件）。"""
import io
import json
import os
import re

ROOT = r"E:\Unreal Engine\demo\Investigator_s_Log\Investigator_s_Log"
DIALOGUE_JSON = os.path.join(ROOT, "Content", "Data", "Dialogue", "DT_Dialogue_Chapter1_Source.json")
REPORT_PATH = os.path.join(ROOT, "Tools", "mixed_narrator_report.txt")

SPEAKER_HINTS = ["船夫", "工头", "多丽丝", "玛格丽特", "露丝", "老水手", "酒保", "主编", "打手"]


def load_rows(path):
    with io.open(path, "r", encoding="utf-8-sig") as f:
        data = json.load(f)
    if isinstance(data, list):
        return data
    if isinstance(data, dict) and isinstance(data.get("Rows"), list):
        return data["Rows"]
    raise SystemExit("unknown json structure")


def main():
    rows = load_rows(DIALOGUE_JSON)
    suspects = []
    for row in rows:
        if row.get("SpeakerId") != "Narrator":
            continue
        nid = row.get("Name", "")
        text = row.get("Text", "") or ""
        if not isinstance(text, str):
            continue
        reasons = set()
        for name in SPEAKER_HINTS:
            for m in re.finditer(name, text):
                tail = text[m.end():m.end() + 16]
                if "：" in tail or ":" in tail:
                    reasons.add("name+colon:" + name)
                    break
        if "「" in text or "」" in text:
            reasons.add("quote")
        for kw in ["开口", "说道", "说：", "道：", "低声", "喊道", "补了一句", "抹了把", "递来"]:
            if kw in text:
                reasons.add("kw:" + kw)
        if reasons:
            suspects.append((nid, ",".join(sorted(reasons)), text))

    lines = ["MIXED_NARRATOR_REPORT", "SUSPECTS: %d" % len(suspects), ""]
    for nid, why, text in suspects:
        lines.append("=" * 60)
        lines.append("NODE: %s" % nid)
        lines.append("WHY : %s" % why)
        lines.append("TEXT: %s" % text)
    with io.open(REPORT_PATH, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

    print("SUSPECTS: %d" % len(suspects))
    print("REPORT: %s" % REPORT_PATH)


if __name__ == "__main__":
    main()