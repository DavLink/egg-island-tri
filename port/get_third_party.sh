#!/bin/sh
# Egg Island Tri - Copyright (C) 2026 DavLink
# SPDX-License-Identifier: GPL-3.0-or-later
# Downloads what the build needs and the repository doesn't include, into port/third_party/ (never committed):
#   SDL2 2.32.10 for MinGW (Windows builds), stb_image.h + stb_truetype.h, Noto Sans + DejaVu Sans and their licenses
#   (the Linux launcher embeds them).
#   sh port/get_third_party.sh [--no-sdl]      (needs curl and tar)
set -eu
cd "$(dirname "$0")"
SDL_VERSION=2.32.10
STB_COMMIT=21866938dc8288aec83f31bb02e655a0d3847cd7
NOTO=https://github.com/notofonts/notofonts.github.io/raw/main/fonts/NotoSans/hinted/ttf
mkdir -p third_party/stb third_party/fonts
get() { [ -f "$2" ] || { echo "  $2"; curl -fsSL -o "$2" "$1"; }; }
get https://raw.githubusercontent.com/nothings/stb/$STB_COMMIT/stb_image.h third_party/stb/stb_image.h
get https://raw.githubusercontent.com/nothings/stb/$STB_COMMIT/stb_truetype.h third_party/stb/stb_truetype.h
get $NOTO/NotoSans-Regular.ttf third_party/fonts/NotoSans-Regular.ttf
get $NOTO/NotoSans-Bold.ttf third_party/fonts/NotoSans-Bold.ttf
get https://raw.githubusercontent.com/notofonts/latin-greek-cyrillic/main/OFL.txt third_party/fonts/NotoSans-OFL.txt
if [ ! -f third_party/fonts/DejaVuSans.ttf ]; then
    echo "  third_party/fonts/DejaVuSans.ttf"
    T=$(mktemp -d)
    curl -fsSL -o "$T/d.tar.bz2" https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.tar.bz2
    tar -xjf "$T/d.tar.bz2" -C "$T"
    cp "$T"/dejavu-fonts-ttf-2.37/ttf/DejaVuSans.ttf third_party/fonts/
    cp "$T"/dejavu-fonts-ttf-2.37/LICENSE third_party/fonts/DejaVu-LICENSE.txt
    rm -rf "$T"
fi
if [ "${1:-}" != "--no-sdl" ] && [ ! -d third_party/SDL2-$SDL_VERSION ]; then
    echo "  third_party/SDL2-$SDL_VERSION"
    T=$(mktemp -d)
    curl -fsSL -o "$T/sdl.tar.gz" https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VERSION/SDL2-devel-$SDL_VERSION-mingw.tar.gz
    tar -xzf "$T/sdl.tar.gz" -C third_party
    rm -rf "$T"
fi
echo "third_party ready"
