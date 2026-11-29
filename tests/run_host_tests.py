#!/usr/bin/env python3
"""Compile and run host-side firmware tests with the local C/C++ compiler."""
from pathlib import Path
import os
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
TESTS = ROOT / "tests"
CXX = os.environ.get("CXX", "g++")
CC = os.environ.get("CC", "gcc")
EXE = ".exe" if os.name == "nt" else ""
COMMON = ["-std=c++11", "-Wall", "-Wextra", "-pedantic", "-Imain"]


def run(command):
    print("+", " ".join(str(x) for x in command), flush=True)
    subprocess.run([str(x) for x in command], cwd=ROOT, check=True)


def cpp_test(name, sources, includes=()):
    output = TESTS / f"{name}{EXE}"
    run([CXX, *COMMON, *includes, TESTS / f"{name}.cpp", *sources, "-o", output])
    run([output])


def check_gbk_font():
    source = (ROOT / "main" / "fonts.h").read_text(encoding="utf-8")
    match = re.search(r"static const Glyph kGlyphs_cn_16\[\] = \{\n(.*?)\n\};", source, re.S)
    assert match, "16px Chinese glyph table not found"
    codepoints = {int(value) for value in re.findall(r"\{(\d+)u,", match.group(1))}
    missing = 0
    for high in range(0x81, 0x100):
        for low in list(range(0x40, 0x7f)) + list(range(0x80, 0xff)):
            try:
                codepoint = ord(bytes((high, low)).decode("gbk"))
            except UnicodeDecodeError:
                continue
            if codepoint not in codepoints:
                missing += 1
    assert missing == 0, f"16px font missing {missing} GBK characters"
    print("GBK font coverage passed")


def main():
    check_gbk_font()
    run([sys.executable, TESTS / "host_qq_music_routing_test.py"])
    run([sys.executable, TESTS / "host_key_behavior_test.py"])
    cjson_obj = TESTS / "cjson_host.o"
    run([CC, "-std=c99", "-Wall", "-Wextra", "-pedantic", "-Ithird_party/cjson",
         "-c", "third_party/cjson/cJSON.c", "-o", cjson_obj])
    cpp_test("host_panel_utils_test", [])
    cpp_test("host_display_region_test", [], ["-Icomponents/port_bsp"])
    cpp_test("host_refresh_schedule_test", [])
    cpp_test("host_shtc3_utils_test", [])
    cpp_test("host_panel_data_test", ["main/panel_data.cpp"])
    cpp_test("host_memo_test", ["main/memo.cpp", cjson_obj], ["-Ithird_party/cjson"])
    cpp_test("host_dashboard_test", ["main/panel_data.cpp", "main/memo.cpp", "main/canvas.cpp", "main/dashboard.cpp", "main/provider_json.cpp", cjson_obj], ["-Ithird_party/cjson"])
    cpp_test("host_provider_json_test", ["main/panel_data.cpp", "main/provider_json.cpp", cjson_obj],
             ["-Ithird_party/cjson"])
    cpp_test("host_trading_schedule_test", ["main/trading_schedule.cpp", cjson_obj],
             ["-Ithird_party/cjson"])
    try:
        from PIL import Image
        image = Image.open(TESTS / "dashboard_host.pbm")
        image.save(TESTS / "dashboard_host.png")
        image.resize((1200, 900), Image.Resampling.NEAREST).save(TESTS / "dashboard_host_preview.png")
        print("Preview: tests/dashboard_host_preview.png")
        gold = Image.open(TESTS / "dashboard_gold_host.pbm")
        gold.save(TESTS / "dashboard_gold_host.png")
        gold.resize((1200, 900), Image.Resampling.NEAREST).save(TESTS / "dashboard_gold_host_preview.png")
        print("Gold preview: tests/dashboard_gold_host_preview.png")
        chat = Image.open(TESTS / "dashboard_chat_host.pbm")
        chat.save(TESTS / "dashboard_chat_host.png")
        chat.resize((1200, 900), Image.Resampling.NEAREST).save(TESTS / "dashboard_chat_host_preview.png")
        print("Chat preview: tests/dashboard_chat_host_preview.png")
        music = Image.open(TESTS / "dashboard_music_host.pbm")
        music.save(TESTS / "dashboard_music_host.png")
        music.resize((1200, 900), Image.Resampling.NEAREST).save(TESTS / "dashboard_music_host_preview.png")
        print("Music preview: tests/dashboard_music_host_preview.png")
        ai_off = Image.open(TESTS / "dashboard_ai_off_host.pbm")
        ai_off.save(TESTS / "dashboard_ai_off_host.png")
        ai_off.resize((1200, 900), Image.Resampling.NEAREST).save(TESTS / "dashboard_ai_off_host_preview.png")
        print("AI off preview: tests/dashboard_ai_off_host_preview.png")
        memo = Image.open(TESTS / "dashboard_memo_host.pbm")
        memo.save(TESTS / "dashboard_memo_host.png")
        memo.resize((1200, 900), Image.Resampling.NEAREST).save(TESTS / "dashboard_memo_host_preview.png")
        print("Memo preview: tests/dashboard_memo_host_preview.png")
    except ImportError:
        print("Pillow not installed; PBM preview is available at tests/dashboard_host.pbm")
    print("All host tests passed")


if __name__ == "__main__":
    main()
