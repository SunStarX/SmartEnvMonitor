#!/usr/bin/env python3
"""Generate compile_commands.json for Cursor/clangd IntelliSense."""

from __future__ import annotations

import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

INCLUDE_DIRS = [
    "Libraries/CMSIS",
    "Libraries/FWlib/inc",
    "User",
    "User/FATFS",
    "User/lcd",
    "User/usart",
    "User/led",
    "User/SysTick",
    "User/dht11",
    "User/buzzer",
    "User/font",
    "User/sdio",
    "User/tjpgd/src",
]

DEFINES = [
    "STM32F10X_HD",
    "USE_STDPERIPH_DRIVER",
]

SOURCE_GLOBS = [
    "User/**/*.c",
    "Libraries/FWlib/src/*.c",
    "Libraries/CMSIS/*.c",
]


def posix(path: Path) -> str:
    return path.as_posix()


def build_flags() -> list[str]:
    flags = [
        "-std=c99",
        "--target=arm-none-eabi",
        "-mcpu=cortex-m3",
        "-mthumb",
        "-Wno-everything",
    ]
    for define in DEFINES:
        flags.append(f"-D{define}")
    for include in INCLUDE_DIRS:
        flags.append(f"-I{posix(ROOT / include)}")
    return flags


def main() -> None:
    flags = build_flags()
    entries: list[dict] = []

    for pattern in SOURCE_GLOBS:
        for source in sorted(ROOT.glob(pattern)):
            if not source.is_file():
                continue
            args = ["clang", *flags, "-c", posix(source)]
            entries.append(
                {
                    "directory": posix(ROOT),
                    "file": posix(source),
                    "command": " ".join(args),
                    "arguments": args,
                }
            )

    out = ROOT / "compile_commands.json"
    out.write_text(json.dumps(entries, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"Wrote {len(entries)} entries to {out}")


if __name__ == "__main__":
    main()
