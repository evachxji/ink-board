#!/usr/bin/env python3
"""Compile and run host-side firmware tests with the local C/C++ compiler."""
from pathlib import Path
import os
import subprocess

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


def main():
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
    cpp_test("host_panel_json_test", ["main/panel_data.cpp", "main/panel_json.cpp", cjson_obj],
             ["-Ithird_party/cjson"])
    cpp_test("host_provider_json_test", ["main/panel_data.cpp", "main/provider_json.cpp", cjson_obj],
             ["-Ithird_party/cjson"])
    try:
        from PIL import Image
        image = Image.open(TESTS / "dashboard_host.pbm")
        image.save(TESTS / "dashboard_host.png")
        image.resize((1200, 900), Image.Resampling.NEAREST).save(TESTS / "dashboard_host_preview.png")
        print("Preview: tests/dashboard_host_preview.png")
        chat = Image.open(TESTS / "dashboard_chat_host.pbm")
        chat.save(TESTS / "dashboard_chat_host.png")
        chat.resize((1200, 900), Image.Resampling.NEAREST).save(TESTS / "dashboard_chat_host_preview.png")
        print("Chat preview: tests/dashboard_chat_host_preview.png")
        memo = Image.open(TESTS / "dashboard_memo_host.pbm")
        memo.save(TESTS / "dashboard_memo_host.png")
        memo.resize((1200, 900), Image.Resampling.NEAREST).save(TESTS / "dashboard_memo_host_preview.png")
        print("Memo preview: tests/dashboard_memo_host_preview.png")
    except ImportError:
        print("Pillow not installed; PBM preview is available at tests/dashboard_host.pbm")
    print("All host tests passed")


if __name__ == "__main__":
    main()
