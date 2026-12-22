#!/bin/bash
set -euo pipefail
usage() {
    echo "Usage: $0 [--identity NAME] [--clean-build] [--destination PATH] [--vulkan-sdk PATH]" >&2
    exit 2
}
[[ $(uname -s) == Darwin ]] || usage
root=$(cd "$(dirname "$0")/../.." && pwd -P)
output="$root/dist"
sdk=${VULKAN_SDK:-}
identity=""
clean_build=OFF
while (( $# )); do
    if [[ "$1" == --clean-build ]]; then
        clean_build=ON
        shift
        continue
    fi
    [[ $# -ge 2 && -n "$2" && "$2" != --* ]] || usage
    case "$1" in
        --identity) [[ "$2" != - ]] || usage; identity=$2 ;;
        --destination) output=$2 ;;
        --vulkan-sdk) sdk=$2 ;;
        *) usage ;;
    esac
    shift 2
done
[[ -d "$sdk" ]] || { echo "Set VULKAN_SDK or pass --vulkan-sdk" >&2; exit 1; }
sdk=$(cd -- "$sdk" && pwd -P)
mkdir -p -- "$output"
output=$(cd -- "$output" && pwd -P)
case "$output" in
    "$root/dist"|"$root/dist/"*) ;;
    /|"$root"|"$root/"*) echo "Use dist or an external destination" >&2; exit 1 ;;
esac
work=$(mktemp -d "$output/.bg2e.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export BG2E_PACKAGE_IDENTITY="$identity"
cmake "-Dclean_build=$clean_build" "-Dwork:PATH=$work" "-DVULKAN_SDK:PATH=$sdk" -P "$root/cmake/sdk/BuildRelease.cmake"
name=$(cat "$work/product-name.txt")
[[ "$name" =~ ^[A-Za-z][A-Za-z0-9_-]*_[0-9]+\.[0-9]+\.[0-9]+_macos_(arm64|x86_64)$ ]]
ln "$work/$name.zip" "$output/$name.zip"
echo "Published $output/$name.zip"
