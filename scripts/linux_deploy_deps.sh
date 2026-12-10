#!/usr/bin/env bash
# Install the pinned AppImage packaging tools alongside this script.
set -euo pipefail

[[ $(uname -s) == Linux ]] || { echo 'Run this script on Linux.' >&2; exit 1; }
version=1-alpha-20251107-1
gtk_commit=7a3fbc31a9e5075073ff8790f26effbac5f84453
case $(uname -m) in
    x86_64) arch=x86_64; digest=c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d ;;
    aarch64) arch=aarch64; digest=620095110d693282b8ebeb244a95b5e911cf8f65f76c88b4b47d16ae6346fcff ;;
    armv7l) arch=armhf; digest=e359161979fa4bee50b92ce7102fb510299caebf34f711d983fba7a8f4bb1c2e ;;
    i?86) arch=i386; digest=a2a88d142aac42db779483ca07c10dbf318b27f514691107fc88a202faae17b5 ;;
    *) echo "Unsupported linuxdeploy architecture: $(uname -m)" >&2; exit 1 ;;
esac

tool_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)/linuxdeploy"
mkdir -p -- "$tool_dir"
work=$(mktemp -d -- "$tool_dir/.download.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT

download() {
    local name=$1 checksum=$2 url=$3
    if [[ -x "$tool_dir/$name" ]] &&
        (cd -- "$tool_dir" && sha256sum --check --status <<< "$checksum  $name"); then
        return
    fi
    curl --fail --location --silent --show-error --retry 3 "$url" -o "$work/$name"
    (cd -- "$work" && sha256sum --check <<< "$checksum  $name")
    chmod 755 "$work/$name"
    mv -fT -- "$work/$name" "$tool_dir/$name"
}

download linuxdeploy "$digest" \
    "https://github.com/linuxdeploy/linuxdeploy/releases/download/$version/linuxdeploy-$arch.AppImage"
download linuxdeploy-plugin-gtk.sh b0f4cbc684a0103a9651f0955b635eaea0096b3a66c0f5a2c2aa337960375171 \
    "https://raw.githubusercontent.com/linuxdeploy/linuxdeploy-plugin-gtk/$gtk_commit/linuxdeploy-plugin-gtk.sh"

# Reuse the verified type-2 runtime so appimagetool can package offline.
offset=$("$tool_dir/linuxdeploy" --appimage-offset)
[[ $offset =~ ^[1-9][0-9]*$ ]] || { echo 'Invalid AppImage runtime offset.' >&2; exit 1; }
head -c "$offset" "$tool_dir/linuxdeploy" > "$work/runtime"
mv -fT -- "$work/runtime" "$tool_dir/runtime"
printf 'Installed linuxdeploy %s and its plugins in %s\n' "$version" "$tool_dir"
