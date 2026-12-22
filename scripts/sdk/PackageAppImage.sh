#!/usr/bin/env bash
set -euo pipefail

die() { echo "$*" >&2; exit 1; }
[[ $(uname -s) == Linux ]] || die 'Run this script on Linux.'
root=$(cd -- "$(dirname -- "$0")/../.." && pwd -P)
output="$root/dist"
sdk=${VULKAN_SDK:-}
clean_build=OFF
while (( $# )); do
    if [[ "$1" == --clean-build ]]; then
        clean_build=ON
        shift
        continue
    fi
    [[ $# -ge 2 && -n "$2" ]] || die "Expected a path after $1"
    case "$1" in
        --destination) output=$2 ;;
        --vulkan-sdk) sdk=$2 ;;
        *) die "Usage: $0 [--clean-build] [--destination PATH] [--vulkan-sdk PATH]" ;;
    esac
    shift 2
done
[[ -d "$sdk" ]] || die 'Set VULKAN_SDK or pass --vulkan-sdk.'
sdk=$(realpath -- "$sdk")
tools="$root/scripts/linuxdeploy"
[[ -x "$tools/linuxdeploy" && -x "$tools/linuxdeploy-plugin-gtk.sh" && -s "$tools/runtime" ]] ||
    die 'Run bash scripts/linux_deploy_deps.sh first.'
for tool in cmake ninja patchelf ldd; do
    command -v "$tool" >/dev/null || die "Missing $tool"
done
output=$(realpath -m -- "$output")
case "$output" in
    "$root/dist"|"$root/dist/"*) ;;
    /|"$root"|"$root/"*) die 'Use dist or an external destination.' ;;
esac
mkdir -p -- "$output"
work=$(mktemp -d -- "$output/.bg2e.XXXXXXXX")
cleanup() {
    if [[ -d "$work/squashfs-root" ]]; then
        find "$work/squashfs-root" -type d -exec chmod u+w -- {} +
    fi
    rm -rf -- "$work"
}
trap cleanup EXIT
cmake "-Dclean_build=$clean_build" "-Dwork:PATH=$work" "-DVULKAN_SDK:PATH=$sdk" -P "$root/cmake/sdk/BuildRelease.cmake"
name=$(cat "$work/product-name.txt")
[[ "$name" =~ ^[A-Za-z][A-Za-z0-9_-]*_[0-9]+\.[0-9]+\.[0-9]+_linux_(arm64|x86_64)$ ]]
ln -T -- "$work/$name.AppImage" "$output/$name.AppImage"
echo "Published $output/$name.AppImage"
