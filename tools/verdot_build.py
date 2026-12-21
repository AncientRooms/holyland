#!/usr/bin/env python3
"""Builds libverdot: Godot as a library that runs mods' GDScript in Holyland (port/include/port/verdot.h), trimmed to
GDScript and the core (verdot/build_profile.py), from the version in verdot/godot.lock with verdot/patches applied.
Godot's source is fetched into the build folder, never into the repository.

  tools/verdot_build.py [--system linux|windows] [--out out/verdot] [--jobs 8]

The library goes to <out>/<system>/ (libverdot.so, or libverdot.dll for Windows, built with llvm-mingw on PATH as
the game's Windows build is). The game's build copies it beside the program when it finds it there (CMake:
KF4_VERDOT_DIR, default out/verdot/<system>). Needs git, Python 3, SCons (pip install scons) and clang or gcc.

A library already built from the same lock, patches, profile and this script is kept (<out>/<system>/BUILT_FROM):
--force builds it again. A release's Linux library is built on Ubuntu 22.04 (tools/release_local.sh), so that it
needs no newer C library than the game."""
import argparse
import os
import shutil
import subprocess
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REPOSITORY = "https://github.com/godotengine/godot.git"
PLATFORMS = {
    "linux": (["platform=linuxbsd", "x11=no", "wayland=no", "alsa=no", "pulseaudio=no", "dbus=no",
               "speechd=no", "fontconfig=no", "udev=no", "touch=no", "cxxflags=-include pthread.h"],
              "libgodot.linuxbsd.template_debug.x86_64.nothreads", "libverdot.so"),
    "windows": (["platform=windows", "arch=x86_64", "use_mingw=yes", "use_llvm=yes", "d3d12=no", "angle=no", "winrt=no"],
                # (SCons names Windows' library .so; it is a DLL)
                "godot.windows.template_debug.x86_64.nothreads", "libverdot.dll"),
}
# what the library is built from: a change to any of them builds it again
INPUTS = ["verdot/godot.lock", "verdot/build_profile.py", "tools/verdot_build.py"]


def run(command, cwd=None):
    print("+", " ".join(str(c) for c in command), flush=True)
    subprocess.run(command, cwd=cwd, check=True)


def fetch(source: Path, tag: str, commit: str) -> None:
    if not (source / ".git").exists():
        run(["git", "clone", "--depth", "1", "--branch", tag, REPOSITORY, str(source)])
    have = subprocess.run(["git", "rev-parse", "HEAD"], cwd=source, capture_output=True, text=True, check=True).stdout.strip()
    if have != commit:
        sys.exit(f"{source} is at {have}, not {commit} ({tag}, verdot/godot.lock)")
    run(["git", "checkout", "--", "."], cwd=source)  # (the patches go on a clean tree)
    for patch in sorted((ROOT / "verdot/patches").glob("*.patch")):
        run(["git", "apply", str(patch)], cwd=source)


def built_from(system: str, compiler: str) -> str:
    digest = hashlib.sha256(f"{system} {compiler}\n".encode())
    for path in [*INPUTS, *sorted(str(p.relative_to(ROOT)) for p in (ROOT / "verdot/patches").glob("*.patch"))]:
        digest.update(path.encode() + b"\0" + (ROOT / path).read_bytes())
    return digest.hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--system", choices=PLATFORMS, default="windows" if os.name == "nt" else "linux")
    parser.add_argument("--out", default=str(ROOT / "out/verdot"))
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    parser.add_argument("--force", action="store_true", help="build even when the library there is up to date")
    args = parser.parse_args()
    tag, commit = (ROOT / "verdot/godot.lock").read_text().split()
    out = Path(args.out)
    options, built, name = PLATFORMS[args.system]
    # (Windows' is llvm-mingw's clang; Linux's clang when there is one, else gcc: Ubuntu 22.04's)
    llvm = args.system == "windows" or shutil.which("clang++") is not None
    target = out / args.system
    stamp = built_from(args.system, "llvm" if llvm else "gcc")
    if not args.force and (target / name).is_file() and (target / "BUILT_FROM").is_file() \
            and (target / "BUILT_FROM").read_text().strip() == stamp:
        print(f"{target / name} is up to date")
        return 0
    source = out / f"godot-{tag}"
    fetch(source, tag, commit)
    linker = ["linker=mold"] if args.system == "linux" and shutil.which("mold") else []
    run([sys.executable, "-m", "SCons", f"profile={ROOT / 'verdot/build_profile.py'}", "progress=no", f"-j{args.jobs}",
         f"use_llvm={'yes' if llvm else 'no'}", *options, *linker], cwd=source)
    target.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source / "bin" / (built + (".llvm" if llvm else "") + ".so"), target / name)
    shutil.copy2(source / "LICENSE.txt", target / "GODOT_LICENSE.txt")
    (target / "BUILT_FROM").write_text(stamp + "\n")
    print(f"{target / name}: {(target / name).stat().st_size / 1e6:.1f} MB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
