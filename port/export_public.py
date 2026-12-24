# Egg Island Tri - Copyright (C) 2026 DavLink
# SPDX-License-Identifier: GPL-3.0-or-later
"""Copy the publishable part of Egg Island Tri to the public repository (github.com/DavLink/egg-island-tri).

Usage: python -I port/export_public.py [DEST]      (default: egg-island-tri/ inside this repository, ignored by it)

Copied: the runtime, the recompiler and the two tools it imports, the widescreen patches and hooks, the front ends,
the updater, the test runner, the build scripts, the launcher pictures (our own art) and, from port/public/, the
public README, .gitignore, the release readmes and the Linux release workflow. Never copied: the ROM, anything
generated from it (disasm/, port/gen/, dist/), the notes (STATE.md, symbols), the other RE tools, graphics-ui/,
third_party/. Refuses anything that looks like ROM data or is unexpectedly large. Files in DEST that are no longer
exported are removed (except .git).
"""
import os, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PORT_FILES = ["apu.c", "apu.h", "cpu.c", "cpu_ops.h", "nes.c", "nes.h", "recomp.py", "recomp_rt.c",
              "widescreen.c", "ws_hooks.c", "ws_patches.txt", "headless.c", "play_win32.c", "play_sdl.c",
              "menu.c", "menu.h", "update.c", "update.h", "rewind.c", "rewind.h", "worldmap.c", "worldmap.h",
              "desktop_icon.c", "desktop_icon.h", "egg.rc", "build.sh", "build_linux.sh", "get_third_party.sh",
              "export_public.py", "linux/Dockerfile", "LICENSE",
              "public/release_readme.txt", "public/release_readme_linux.txt",
              "assets/background.png", "assets/egg.png", "assets/wordmark.png", "assets/icon.png", "assets/egg.ico"]
TOOL_FILES = ["dis6502.py", "entry_plan.py", "extra_entries.txt"]
TOP = [("port/public/README.md", "README.md"), ("port/public/gitignore", ".gitignore"), ("CHANGELOG.md", "CHANGELOG.md"),
       ("port/LICENSE", "LICENSE"), ("port/public/recomp.json", ".recomp.json"), ("port/public/linux-release.yml", ".github/workflows/linux-release.yml"),
       ("port/public/FUNDING.yml", ".github/FUNDING.yml")]
MAX_SIZE, MAX_ASSET = 200 * 1024, 1024 * 1024

def check(path):
    data = open(path, "rb").read()
    limit = MAX_ASSET if "/assets/" in path.replace("\\", "/") else MAX_SIZE
    if len(data) > limit: sys.exit("refusing %s: larger than %d bytes" % (path, limit))
    if data[:4] == b"NES\x1a" or path.lower().endswith((".nes", ".fds", ".unf", ".ips", ".bps", ".state")):
        sys.exit("refusing %s: looks like ROM data" % path)

def main():
    dest = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "egg-island-tri"))
    pairs = [(os.path.join(HERE, f), os.path.join("port", f)) for f in PORT_FILES]
    pairs += [(os.path.join(ROOT, "tools", f), os.path.join("tools", f)) for f in TOOL_FILES]
    pairs += [(os.path.join(ROOT, s), d) for s, d in TOP]
    for src, _ in pairs:
        if not os.path.exists(src): sys.exit("missing %s" % src)
        check(src)
    wanted = {os.path.normpath(d) for _, d in pairs}
    os.makedirs(dest, exist_ok=True)
    for dirpath, dirs, files in os.walk(dest):       # remove what is no longer exported
        if ".git" in dirs: dirs.remove(".git")
        for f in files:
            rel = os.path.normpath(os.path.relpath(os.path.join(dirpath, f), dest))
            if rel not in wanted: os.remove(os.path.join(dirpath, f)); print("removed", rel)
    for src, d in pairs:
        out = os.path.join(dest, d)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        shutil.copyfile(src, out)
    print("exported %d files to %s" % (len(pairs), dest))

if __name__ == "__main__":
    main()
