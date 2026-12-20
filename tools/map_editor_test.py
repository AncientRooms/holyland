#!/usr/bin/env python3
"""Tests Verdot, the mod editor (editor/godot), in Godot itself, without a window: opens maps, changes them, saves, opens
them again (tests/map_editor/test.gd). Works on a copy in a temporary folder with Godot settings of its own.

  tools/map_editor_test.py --godot <Godot 4.4 or newer> --kf4 out/linux-clang/kf4 --disc <image> [--maps 99,0]
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TIMEOUT_S = 60


def copy_project(to: Path) -> None:
    shutil.copytree(ROOT / "editor/godot", to, ignore=shutil.ignore_patterns(".godot", ".holyland", "maps", "my_maps", "my-mod"))
    shutil.copytree(ROOT / "tests/map_editor", to / "addons/verdot_test")
    project = to / "project.godot"
    plugin = '"res://addons/verdot/plugin.cfg"'
    text = project.read_text()
    assert plugin in text
    project.write_text(text.replace(plugin, plugin + ', "res://addons/verdot_test/plugin.cfg"'))


def read(log: Path) -> str:
    return log.read_text(errors="replace")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--kf4", required=True)
    parser.add_argument("--disc", required=True)
    parser.add_argument("--maps", default="99,0")
    parser.add_argument("--play", action="store_true", help="start the game on the last map too (a window, for seconds)")
    parser.add_argument("--keep", help="a folder for the mod the test made, to try in the game (--mods)")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="map_editor_test_") as folder:
        work = Path(folder)
        copy_project(work / "project")
        env = dict(os.environ, TEST_KF4=str(Path(args.kf4).resolve()),
                   TEST_MAPS=args.maps, TEST_PLAY="1" if args.play else "", XDG_CONFIG_HOME=str(work / "config"), XDG_DATA_HOME=str(work / "data"),
                   XDG_CACHE_HOME=str(work / "cache"), KF4_DATA_DIR=str(work / "holyland"))
        # the disc is found as a player's is: the launcher's, not one chosen in the dock
        (work / "holyland").mkdir()
        (work / "holyland/launcher.json").write_text(json.dumps({"disc": str(Path(args.disc).resolve())}))
        log = work / "godot.log"
        with log.open("w") as out:
            godot = subprocess.Popen([args.godot, "--headless", "--editor", "--path", str(work / "project")], env=env,
                                     stdout=out, stderr=subprocess.STDOUT)
            end = time.monotonic() + TIMEOUT_S
            while godot.poll() is None and time.monotonic() < end and "SCRIPT ERROR" not in read(log):
                time.sleep(0.2)
            if godot.poll() is None:  # (a script error stops the test before it can quit)
                time.sleep(1)  # the rest of the message
                godot.kill()
            result = godot.wait()
        text = read(log)
        if args.keep:
            shutil.copytree(work / "project/mods", args.keep, dirs_exist_ok=True)
    print(text)
    if "SCRIPT ERROR" in text:
        print("FAIL: errors in the scripts")
        return 1
    if result < 0:
        print(f"FAIL: not done in {TIMEOUT_S} seconds, or it crashed (signal {-result})")
        return 1
    return result


if __name__ == "__main__":
    sys.exit(main())
