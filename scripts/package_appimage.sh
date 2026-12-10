#!/usr/bin/env bash
# Usage: ./scripts/package_appimage.sh [--allow-dirty] DESTINATION
# Requires the normal Linux packaging prerequisites, plus tools from
# ./scripts/linux_deploy_deps.sh. Build on the oldest supported system.
set -euo pipefail

die() {
    printf 'Error: %s\n' "$*" >&2
    exit 1
}

package_application() {
    local app=$1 title=$2 icon=$3
    local appdir="$work/$app.AppDir"
    local output="$app-$build_id-$(uname -m).AppImage"

    [[ ! -e "$destination/$output" && ! -L "$destination/$output" ]] ||
        die "Output already exists: $destination/$output"

    # PlatformTools resolves both resource directories relative to /proc/self/exe.
    mkdir -p -- "$appdir/usr/bin" "$appdir/usr/share/doc/$app"
    cp -a -- "$package/assets" "$package/shaders" "$appdir/usr/bin/"
    cp -a -- "$package/licenses" "$package/build-info.json" "$appdir/usr/share/doc/$app/"
    cp -- "$package/$icon" "$work/$app.png"
    cat > "$work/$app.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=$title
Exec=$app
Icon=$app
Categories=Graphics;3DGraphics;
Terminal=false
DESKTOP

    # linuxdeploy excludes the GLVND OpenGL entry points and dispatch library
    # by default. Bundle the copies resolved for this engine and architecture.
    local dependencies soname library
    local gl_libraries=()
    dependencies=$(LC_ALL=C ldd "$package/libbg2e.so")
    for soname in libOpenGL.so.0 libGLdispatch.so.0; do
        library=$(awk -v name="$soname" '$1 == name && $2 == "=>" {
            sub(/^[[:space:]]*[^[:space:]]+ => /, "")
            sub(/ \(0x[[:xdigit:]]+\)$/, "")
            print
        }' <<< "$dependencies")
        [[ -f "$library" ]] || die "Cannot resolve $soname for $package/libbg2e.so"
        gl_libraries+=(--library "$library")
    done

    # linuxdeploy resolves transitive ELF dependencies and sets relative RPATHs.
    # The GTK plugin deploys resources and modules loaded at runtime.
    DEPLOY_GTK_VERSION=3 "$tool_dir/linuxdeploy" \
        --appdir "$appdir" --executable "$package/$app" \
        --library "$package/libbg2e.so" "${gl_libraries[@]}" --desktop-file "$work/$app.desktop" \
        --icon-file "$work/$app.png" --plugin gtk

    # SDL initializes libdecor on Wayland before Composer opens a GTK dialog.
    # Let GDK select the session backend instead of forcing the plugin's X11 override.
    sed -i '/^export GDK_BACKEND=x11[[:space:]]/d' "$appdir/apprun-hooks/linuxdeploy-plugin-gtk.sh"
    LDAI_OUTPUT="$work/$output" "$tool_dir/linuxdeploy" --appdir "$appdir" --output appimage

    [[ -x "$work/$output" ]] || die "Missing executable AppImage: $output"
    ln -- "$work/$output" "$destination/$output"
    printf 'AppImage: %s\n' "$destination/$output"
}

package_options=()
if [[ ${1:-} == --allow-dirty ]]; then
    package_options+=(--allow-dirty)
    shift
fi
if (( $# != 1 )); then
    printf 'Usage: %s [--allow-dirty] DESTINATION\n' "$0" >&2
    exit 2
fi
[[ $(uname -s) == Linux ]] || die 'Run this script on Linux.'
[[ -d $1 ]] || die 'Create the destination directory first.'
script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
tool_dir="$script_dir/linuxdeploy"
[[ -x "$tool_dir/linuxdeploy" && -x "$tool_dir/linuxdeploy-plugin-gtk.sh" && -s "$tool_dir/runtime" ]] ||
    die 'Run scripts/linux_deploy_deps.sh to prepare the local AppImage tools.'
export PATH="$tool_dir:$PATH"
export LDAI_RUNTIME_FILE="$tool_dir/runtime"
export APPIMAGE_EXTRACT_AND_RUN=1
plugins=$("$tool_dir/linuxdeploy" --list-plugins 2>&1) || die "$plugins"
for plugin in gtk appimage; do
    [[ $plugins == *"linuxdeploy-plugin-$plugin"* ]] || die "Install the linuxdeploy $plugin plugin."
done

destination=$(cd -- "$1" && pwd -P)
build_id=$(git -C "$script_dir" rev-parse --short=12 HEAD)
package="$destination/bg2engine_$build_id"

"$script_dir/package_linux.sh" "${package_options[@]}" Release "$destination"

work=$(mktemp -d -- "$destination/.bg2e-appimage.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
package_application bg2e_composer 'BG2E Composer' assets/material-editor-icon.png
