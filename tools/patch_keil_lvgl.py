#!/usr/bin/env python3
"""将 LVGL 源文件与移植层加入 Keil uvprojx 工程."""
from __future__ import annotations

import os
import re
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROJ = ROOT / "Project" / "RVMDK（uv5）" / "SmartEnvMonitor.uvprojx"
LVGL_SRC = ROOT / "Middlewares" / "LVGL" / "lvgl-8.3.11" / "src"

SKIP_PARTS = {
    "arm2d",
    "swm341_dma2d",
    "stm32_dma2d",
    "nema_gfx",
    "sdl",
    "examples",
    "demos",
    "nxp",
    "renesas",
    os.path.join("extra", "libs"),
    os.path.join("extra", "widgets"),
    os.path.join("extra", "others"),
}
SKIP_FILES = {
    "lv_templ.c",
    "lv_objx_templ.c",
}


def should_skip(path: Path) -> bool:
    rel = path.relative_to(LVGL_SRC)
    rel_posix = rel.as_posix()
    for part in SKIP_PARTS:
        if part.replace("\\", "/") in rel_posix:
            return True
    if path.name in SKIP_FILES:
        return True
    if path.name.startswith("lv_font_montserrat_") and path.name not in {
        "lv_font_montserrat_14.c",
        "lv_font_montserrat_16.c",
        "lv_font_montserrat_20.c",
    }:
        return True
    if path.name.startswith("lv_font_") and not path.name.startswith("lv_font_montserrat_"):
        if path.name not in {"lv_font.c", "lv_font_fmt_txt.c"}:
            return True
    if path.name in {
        "lv_font_loader.c",
        "lv_arc.c",
        "lv_line.c",
        "lv_grid.c",
        "lv_anim_timeline.c",
        "lv_theme_basic.c",
        "lv_theme_mono.c",
    }:
        return True
    return False


def rel_keil(path: Path) -> str:
    rel = os.path.relpath(path, PROJ.parent).replace("/", "\\")
    if not rel.startswith(".."):
        rel = "..\\..\\" + rel.replace(str(ROOT.name) + "\\", "", 1)
    return rel


def collect_lvgl_c_files() -> list[Path]:
    files = sorted(LVGL_SRC.rglob("*.c"))
    return [p for p in files if not should_skip(p)]


def make_file_node(filename: str, filepath: str) -> ET.Element:
    f = ET.Element("File")
    ET.SubElement(f, "FileName").text = filename
    ET.SubElement(f, "FileType").text = "1"
    ET.SubElement(f, "FilePath").text = filepath
    return f


def make_group(name: str, files: list[tuple[str, str]]) -> ET.Element:
    g = ET.Element("Group")
    ET.SubElement(g, "GroupName").text = name
    files_el = ET.SubElement(g, "Files")
    for fn, fp in files:
        files_el.append(make_file_node(fn, fp))
    return g


def patch_includes_and_defines(text: str) -> str:
    inc_add = [
        "..\\..\\Middlewares\\LVGL\\lvgl-8.3.11",
        "..\\..\\User\\lvgl_port",
    ]
    for inc in inc_add:
        if inc not in text:
            text = text.replace(
                "<IncludePath>..\\..\\Libraries\\CMSIS;..\\..\\User;..\\..\\User\\core;..\\..\\Libraries\\FWlib\\inc;..\\..\\Middlewares\\LVGL\\lvgl-8.3.11;..\\..\\User\\lvgl_port</IncludePath>",
                "<IncludePath>..\\..\\Libraries\\CMSIS;..\\..\\User;..\\..\\User\\core;..\\..\\Libraries\\FWlib\\inc;..\\..\\Middlewares\\LVGL\\lvgl-8.3.11;..\\..\\User\\lvgl_port;"
                + inc
                + "</IncludePath>",
                1,
            )
    if "LV_CONF_INCLUDE_SIMPLE" not in text:
        text = text.replace(
            "<Define>STM32F10X_HD, USE_STDPERIPH_DRIVER</Define>",
            "<Define>STM32F10X_HD, USE_STDPERIPH_DRIVER, LV_CONF_INCLUDE_SIMPLE</Define>",
            1,
        )
    return text


def main() -> None:
    if not PROJ.exists():
        raise SystemExit(f"Project not found: {PROJ}")
    if not LVGL_SRC.exists():
        raise SystemExit(f"LVGL source not found: {LVGL_SRC}")

    raw = PROJ.read_text(encoding="utf-8")
    raw = patch_includes_and_defines(raw)

    tree = ET.ElementTree(ET.fromstring(raw))
    root = tree.getroot()
    target = root.find("Targets/Target")
    if target is None:
        raise SystemExit("Target node missing")

    groups = target.find("Groups")
    if groups is None:
        raise SystemExit("Groups node missing")

    # 移除旧的 LVGL 组
    for g in list(groups.findall("Group")):
        name = g.findtext("GroupName")
        if name and name.startswith("LVGL"):
            groups.remove(g)

    lvgl_files: list[tuple[str, str]] = []
    for p in collect_lvgl_c_files():
        lvgl_files.append((p.name, rel_keil(p)))

    port_files = [
        ("lv_port_disp.c", "..\\..\\User\\lvgl_port\\lv_port_disp.c"),
        ("lv_port_tick.c", "..\\..\\User\\lvgl_port\\lv_port_tick.c"),
    ]
    ui_files = [
        ("ui_desktop_tv.c", "..\\..\\User\\ui\\ui_desktop_tv.c"),
    ]

    groups.append(make_group("LVGL", lvgl_files))
    groups.append(make_group("LVGL_PORT", port_files))
    groups.append(make_group("LVGL_UI", ui_files))

    ET.indent(tree, space="  ")
    out = ET.tostring(root, encoding="unicode")
    if not out.startswith("<?xml"):
        out = '<?xml version="1.0" encoding="UTF-8" standalone="no" ?>\n' + out
    PROJ.write_text(out, encoding="utf-8")
    print(f"Patched {PROJ.name}: LVGL {len(lvgl_files)} files, port 2, ui 1")


if __name__ == "__main__":
    main()
