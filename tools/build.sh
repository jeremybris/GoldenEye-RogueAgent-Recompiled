#!/bin/sh
# Builds the port on Linux: GoldenEyeRA with libdxcompiler.so and the compiler folder it needs, in
# out/build/linux-release or $GE_BUILD_DIR. Needs clang, lld, cmake 3.25, ninja, git, python3 and the development
# packages SDL builds against; README.md lists them. Run it again after changing the sources.
#   GE_ISO=<your disc image.iso> tools/build.sh
set -e
cd "$(dirname "$0")/.."
if [ ! -f assets/default.xbe ]; then
    if [ -z "$GE_ISO" ]; then
        echo "assets/default.xbe is missing. Name your disc image once:  GE_ISO=<your disc image.iso> tools/build.sh"
        exit 1
    fi
    python3 tools/xiso.py extract "$GE_ISO" assets default.xbe
fi
build="${GE_BUILD_DIR:-out/build/linux-release}"
[ -f "$build/build.ninja" ] || cmake --preset linux-release -B "$build"
cmake --build "$build" "$@"
echo BUILD OK
