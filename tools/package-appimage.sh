#!/bin/bash
# Turns a packed Linux release (tools/package-linux.sh) into an AppImage with the same files, beside it:
# GoldenEyeRA-<version>-Linux-x64.AppImage. RecompLauncher takes this one and unpacks it into the game's folder.
#
#   tools/package-appimage.sh GoldenEyeRA-v0.1.4-Linux-x64.tar.xz [runtime-x86_64]
#
# Needs mksquashfs (squashfs-tools). The second argument is the AppImage project's runtime, the small program at the
# front of the file that mounts the rest; without it the release named below is downloaded. Either way it must be that
# exact file.
set -euo pipefail
runtime_url="https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64"
runtime_sha256="2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d"
archive="$(readlink -f "${1:?usage: package-appimage.sh <release>.tar.xz [runtime-x86_64]}")"
runtime="${2:-}"
here="$(cd "$(dirname "$0")" && pwd)"
name="$(basename "$archive" .tar.xz)"
out="$(dirname "$archive")/$name.AppImage"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
if [ -z "$runtime" ]; then
    runtime="$work/runtime"
    curl -fsSL -o "$runtime" "$runtime_url"
fi
echo "$runtime_sha256  $runtime" | sha256sum -c --quiet
# the files keep their times: the game tells by its program's whether the code it built is still current
tar -C "$work" -xJf "$archive"
dir="$work/$name"
[ -x "$dir/GoldenEyeRA" ] && [ -f "$dir/recomplauncher.json" ] || { echo "$archive is not a packed release."; exit 1; }
install -m 755 "$here/appimage/AppRun" "$dir/AppRun"
install -m 644 "$here/appimage/goldeneye-ra.desktop" "$here/appimage/goldeneye-ra.png" "$dir/"
ln -s goldeneye-ra.png "$dir/.DirIcon"

mksquashfs "$dir" "$work/image" -root-owned -noappend -no-progress -comp zstd -Xcompression-level 19 -b 1M -quiet
rm -f "$out"
cat "$runtime" "$work/image" > "$out"
chmod +x "$out"
echo "$out  $(du -h "$out" | cut -f1)"
