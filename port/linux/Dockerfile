# Egg Island Tri - Copyright (C) 2026 DavLink
# SPDX-License-Identifier: GPL-3.0-or-later
# Build environment of the Linux version (see ../build_linux.sh).
# Ubuntu 18.04 has glibc 2.27, so the binary built here runs on any distro with glibc 2.27 or newer.
# SDL2 is built from the official source release as a static library; its X11, Wayland, audio and gamepad
# backends stay loaded at run time (dlopen), so players need nothing installed beyond a normal desktop.
FROM ubuntu:18.04

ARG SDL_VERSION=2.32.10
ENV DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential pkg-config ca-certificates curl file python3 librsvg2-bin \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxinerama-dev libxss-dev \
        libxkbcommon-dev libwayland-dev libegl1-mesa-dev libgl1-mesa-dev libgles2-mesa-dev \
        libdrm-dev libgbm-dev libasound2-dev libpulse-dev libudev-dev libdbus-1-dev \
    && rm -rf /var/lib/apt/lists/*

# SDL2, static, into /opt/sdl2 (with its license, which the release ships)
RUN curl -fsSL -o /tmp/sdl.tar.gz \
        https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL2-${SDL_VERSION}.tar.gz \
    && tar -xzf /tmp/sdl.tar.gz -C /tmp \
    && cd /tmp/SDL2-${SDL_VERSION} \
    && ./configure --prefix=/opt/sdl2 --enable-static --disable-shared --disable-rpath \
    && make -j"$(nproc)" && make install \
    && cp LICENSE.txt /opt/sdl2/LICENSE.txt \
    && cd / && rm -rf /tmp/sdl.tar.gz /tmp/SDL2-${SDL_VERSION}


WORKDIR /src
