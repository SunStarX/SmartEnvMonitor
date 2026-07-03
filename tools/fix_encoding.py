#!/usr/bin/env python3
"""Convert GBK-encoded C/H sources to UTF-8; fix mojibake in UTF-8 files."""

import glob
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCAN_ROOTS = [
    os.path.join(ROOT, "User"),
    os.path.join(ROOT, "Libraries"),
    os.path.join(ROOT, "Project"),
]


def fix_mojibake(text: str) -> str:
    """GBK bytes mis-decoded as Latin-1 then stored as UTF-8."""
    try:
        return text.encode("latin-1").decode("gbk")
    except (UnicodeDecodeError, UnicodeEncodeError):
        return text


def has_mojibake(text: str) -> bool:
    if "\u951f" in text or "\u95ff" in text:
        return True
    markers = (
        "\u0374\u0377",  # 液晶 common mojibake start
        "\u02b5\u0328",  # 实验
        "\u02b1\u0327",  # 论坛
    )
    for line in text.splitlines():
        if not any(line.strip().startswith(p) for p in ("//", "*", "/*", " *")):
            continue
        cjk = sum(1 for c in line if "\u4e00" <= c <= "\u9fff")
        if cjk > 0:
            continue
        latin_hi = sum(1 for c in line if "\u00a0" <= c <= "\u00ff")
        if latin_hi >= 6:
            return True
        for m in markers:
            if m in line:
                return True
    return False


def process_file(path: str) -> str:
    with open(path, "rb") as f:
        data = f.read()

    # Pure GBK file
    try:
        data.decode("utf-8")
        is_utf8 = True
    except UnicodeDecodeError:
        is_utf8 = False

    if not is_utf8:
        try:
            text = data.decode("gbk")
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(text.replace("\r\n", "\n"))
            return "gbk->utf8"
        except UnicodeDecodeError:
            return "skip"

    text = data.decode("utf-8")
    if has_mojibake(text):
        fixed = fix_mojibake(text)
        if fixed != text:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(fixed.replace("\r\n", "\n"))
            return "mojibake-fixed"
    return "ok"


def main():
    results = {"gbk->utf8": [], "mojibake-fixed": [], "ok": [], "skip": []}
    for root in SCAN_ROOTS:
        if not os.path.isdir(root):
            continue
        for path in glob.glob(os.path.join(root, "**", "*"), recursive=True):
            if not path.endswith((".c", ".h")):
                continue
            status = process_file(path)
            results[status].append(path)

    print(f"GBK -> UTF-8: {len(results['gbk->utf8'])}")
    for p in results["gbk->utf8"]:
        print(f"  {p}")
    print(f"Mojibake fixed: {len(results['mojibake-fixed'])}")
    for p in results["mojibake-fixed"]:
        print(f"  {p}")
    print(f"Skipped: {len(results['skip'])}")


if __name__ == "__main__":
    main()
