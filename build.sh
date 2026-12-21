#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
# Build GRDN-1 with fm1-base (base/, a git submodule).
#   ./build.sh [--release X.Y] [--host | --web]
#   JIELI_TOOLCHAIN  JieLi Linux toolchain (default: base/.toolchain, else ~/.jieli/toolchain)
#   AC79_SDK         JieLi AC79 SDK (default: base/.toolchain, else ~/fw-AC79_AIoT_SDK)
#   PYTHON           a Python with Pillow (and libraqm, for the fonts)
set -e
cd "$(dirname "$0")"
if [ -z "${JIELI_TOOLCHAIN:-}" ]; then
    if [ -x base/.toolchain/jieli/toolchain/pi32v2/bin/clang ]; then
        export JIELI_TOOLCHAIN="$PWD/base/.toolchain/jieli/toolchain"
    else
        export JIELI_TOOLCHAIN="$HOME/.jieli/toolchain"
    fi
fi
if [ -z "${AC79_SDK:-}" ]; then
    if [ -f base/.toolchain/ac79-sdk/cpu/wl82/tools/uboot.boot ]; then
        export AC79_SDK="$PWD/base/.toolchain/ac79-sdk"
    else
        export AC79_SDK="$HOME/fw-AC79_AIoT_SDK"
    fi
fi
PY="${PYTHON:-python3}"
[ -f base/tools/build.py ] || { echo "build.sh: no fm1-base in base/ (git submodule update --init --recursive)"; exit 1; }
"$PY" -c 'import PIL' 2>/dev/null || { echo "build.sh: $PY has no Pillow (pip3 install Pillow)"; exit 1; }
"$PY" base/tools/build.py app "$@"

release=
prev=
for arg in "$@"; do
    if [ "$prev" = release ]; then
        release=$arg
        break
    fi
    prev=
    [ "$arg" = --release ] && prev=release
done
if [ -n "$release" ] && [ -f "app/build/grdn-1-$release.fwsc" ]; then
    mv "app/build/grdn-1-$release.fwsc" "app/build/grdn-1-v$release.fwsc"
fi
