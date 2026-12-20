#!/usr/bin/env python3
"""A mod's part of a save (port/include/port/mod_save.h) in the game itself, headless, with quick saves:

  - without mods, a build without the mod section (--old) and this one write the same save, byte for byte
  - a save made in a mod's own map loads there again, with what the map keeps
  - the old build loads that save too, in the disc's map where the player last stood
  - with the mod off the save loads, and saved again it still has the mod's part, which is back with the mod

  tools/mod_save_test.py --kf4 out/linux-clang/kf4 --old <older build>/kf4 --disc <image> --mods <a mods folder>

The mods folder has one mod, with a map of its own that new games start on. About half a minute.
"""
import argparse
import json
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HEADER = 40
PLAYED = 2400  # a vblank at which the new game is in play
# to a new game, with no more presses than the screens there are without the game's opening
TO_THE_TITLE = "100 CROSS 4\n300 START 4\n"
THROUGH_THE_OPENING = "".join(f"{vblank} CROSS 4\n" for vblank in range(700, 1500, 100))
TO_A_MODS_START = TO_THE_TITLE + """400 START 4
500 CROSS 4
700 CROSS 4
1000 ly=0 60
"""
failed = 0


def check(what, ok, detail=""):
    global failed
    failed += not ok
    print(("ok   " if ok else "FAIL ") + what + (f"  ({detail})" if detail and not ok else ""))


class Save:
    """A quick save's parts"""

    def __init__(self, path):
        self.raw = path.read_bytes()
        size, info = struct.unpack_from("<II", self.raw, 20)
        body = self.raw[HEADER + info:]
        assert len(body) == size
        blocks = struct.unpack_from("<I", body, 4)[0]
        self.image, self.section = body[:blocks + blocks // 128], body[blocks + blocks // 128:]
        self.mods = json.loads(zlib.decompress(self.section[20:])) if self.section else None

    def without_time(self):  # (when it was written, and the hash over that)
        return self.raw[:32] + self.raw[HEADER + 8:]


def play(kf4, disc, folder, mods, presses, options, frames):
    """The game played to a new game's start and on; its log"""
    folder.mkdir()
    pad = folder / "presses.pad"
    pad.write_text(presses)
    command = [kf4, "--disc", disc, "--headless", "--no-audio", "--saves", "none", "--mods", mods, "--fast", "--invincible",
               "--clock", "2026-01-01T12:00:00", "--input", str(pad), "--log", "-",
               "--frames", str(frames), *options]
    env = {"PATH": "/usr/bin:/bin", "HOME": str(folder), "KF4_DATA_DIR": str(folder)}
    run = subprocess.run(command, env=env, capture_output=True, text=True, errors="replace", timeout=100)
    (folder / "log.txt").write_text(run.stdout + run.stderr)
    return run.stdout + run.stderr


def loaded(log):
    """(map, x, "as saved" ...) of the quick load"""
    found = re.search(r"quick loaded: map (\w+) pos (\S+),(\S+),(\S+) heading \S+ .*?\((.*)\)", log)
    return (int(found[1], 16), float(found[2]), found[5]) if found else (None, 0, log[-600:])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("kf4", "old", "disc", "mods"):
        parser.add_argument("--" + name, required=True)
    args = parser.parse_args()
    now, old = str(Path(args.kf4).resolve()), str(Path(args.old).resolve())
    mods = str(Path(args.mods).resolve())
    with tempfile.TemporaryDirectory(prefix="mod_save_", dir=ROOT / "out") as temp:
        work = Path(temp)

        def save(kf4, name, with_mods):
            presses = (ROOT / "tests/walk.pad").read_text() if with_mods == "none" else TO_A_MODS_START
            play(kf4, args.disc, work / ("run-" + name), with_mods, presses, ["--quick-save-at", f"{PLAYED}:{work / name}"], PLAYED + 60)

        def load(kf4, name, with_mods, then=None):
            more = ["--quick-save-at", f"{PLAYED}:{work / then}"] if then else []
            presses = TO_THE_TITLE + (THROUGH_THE_OPENING if with_mods == "none" else "")
            run = f"load-{name}-{Path(kf4).stat().st_ino}-{with_mods != 'none'}"
            return play(kf4, args.disc, work / run, with_mods, presses, ["--quick-load", f"350:{work / name}", *more], PLAYED + 60)

        with ThreadPoolExecutor(3) as pool:
            list(pool.map(lambda a: save(*a), [(old, "old", "none"), (now, "vanilla", "none"), (now, "modded", mods)]))
        vanilla, modded = Save(work / "vanilla"), Save(work / "modded")
        check("without mods: the same save as the old build's", vanilla.without_time() == Save(work / "old").without_time())
        check("  with no mod section", vanilla.mods is None)
        maps = modded.mods["maps"] if modded.mods else {}
        place = (modded.mods or {}).get("place", {})
        start = maps.get(place.get("map"), {}).get("number")
        check("in a mod's map: the section has the map and the place", start is not None and "script_flags" in maps[place["map"]])
        check("  the image's size is a vanilla one's", len(modded.image) == len(vanilla.image))

        with ThreadPoolExecutor(3) as pool:
            with_mod = pool.submit(load, now, "modded", mods, "again")
            on_old = pool.submit(load, old, "modded", "none")
            without = pool.submit(load, now, "modded", "none", "carried")
        there, x, how = loaded(with_mod.result())
        check("loaded with the mod: in its map, as saved", there == start and "as saved" in how, how)
        again = Save(work / "again").mods["maps"][place["map"]]
        check("  with what the map kept", again["script_flags"] == maps[place["map"]]["script_flags"])
        there, _, how = loaded(on_old.result())
        check("the old build loads it, in the disc's first map", there == 0x63, how)
        there, _, how = loaded(without.result())
        check("with the mod off it loads there too", there == 0x63, how)
        carried = Save(work / "carried")
        kept = {name: {k: v for k, v in state.items() if k != "number"} for name, state in maps.items()}
        check("  and saved again, still has the mod's part", carried.mods is not None and carried.mods["maps"] == kept)

        there, _, how = loaded(load(now, "carried", mods, "back"))
        check("with the mod on again: where the save without it was", there == 0x63, how)
        back = Save(work / "back").mods["maps"]
        check("  and the mod's maps are as they were", {n: s.get("script_flags") for n, s in back.items()} ==
              {n: s.get("script_flags") for n, s in maps.items()})
        if failed:
            print("--- the runs' last lines")
            for log in sorted(work.glob("*/log.txt")):
                print(log.parent.name, "\n   ", "\n    ".join(log.read_text().splitlines()[-6:]))
    print(f"{failed} failed")
    return failed != 0


if __name__ == "__main__":
    sys.exit(main())
