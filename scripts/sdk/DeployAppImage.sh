#!/usr/bin/env bash
# Private driver. BuildRelease supplies a fresh working directory and validated names.
set -euo pipefail
tools=$1 appdir=$2 app=$3 plugin=$4 image=$5
inputs="$PWD/inputs"
die() { echo "$*" >&2; exit 1; }

unset LD_LIBRARY_PATH LD_PRELOAD
export PATH="$tools:$PATH" LDAI_RUNTIME_FILE="$tools/runtime" APPIMAGE_EXTRACT_AND_RUN=1
plugins=$("$tools/linuxdeploy" --list-plugins 2>&1) || die "$plugins"
for format in gtk appimage; do
    [[ $plugins == *"linuxdeploy-plugin-$format"* ]] || die "Missing linuxdeploy plugin: $format"
done

# ldd lists the transitive closure. Include GLVND entry points even when
# linuxdeploy would normally leave them to the host.
dependencies() {
    local report
    report=$(LC_ALL=C ldd "$1") || die "Cannot inspect $1"
    [[ $report != *" => not found"* ]] || die "Unresolved dependency for $1: $report"
    printf '%s\n' "$report"
}
resolve() {
    awk -v name="$1" '$1 == name && $2 == "=>" {
        sub(/^[[:space:]]*[^[:space:]]+ => /, "")
        sub(/ \(0x[[:xdigit:]]+\)$/, "")
        print
    }'
}
report=$(dependencies "$inputs/libbg2e.so")
extra=()
gl_names=()
for soname in libOpenGL.so.0 libGLdispatch.so.0; do
    library=$(resolve "$soname" <<< "$report")
    [[ -z $library ]] && continue
    [[ -f $library ]] || die "Cannot resolve $soname"
    extra+=(--library "$library")
    gl_names+=("$soname")
done

# Pass the module as an explicit ELF input, including its private dependencies.
DEPLOY_GTK_VERSION=3 "$tools/linuxdeploy" --appdir "$appdir" \
    --executable "$inputs/$app" --library "$inputs/libbg2e.so" \
    --library "$inputs/plugins/$plugin" "${extra[@]}" \
    --desktop-file "$inputs/$app.desktop" --icon-file "$inputs/$app.png" --plugin gtk
bin="$appdir/usr/bin"
lib="$appdir/usr/lib"
mv -- "$lib/$plugin" "$bin/plugins/$plugin"
patchelf --set-rpath '$ORIGIN/../lib' "$bin/$app"
patchelf --set-rpath '$ORIGIN/../../lib' "$bin/plugins/$plugin"
patchelf --set-rpath '$ORIGIN' "$lib/libbg2e.so"
# Keep the GTK integration while allowing GDK to select Wayland or X11.
sed -i -E '/^export GDK_BACKEND=x11([[:space:]]|$)/d' "$appdir/apprun-hooks/linuxdeploy-plugin-gtk.sh"
LDAI_OUTPUT="$PWD/$image" "$tools/linuxdeploy" --appdir "$appdir" --output appimage
[[ -x $image ]] || die "Missing executable $image"
unset APPIMAGE_EXTRACT_AND_RUN
"./$image" --appimage-extract >/dev/null
tree="$PWD/squashfs-root"
bin="$tree/usr/bin"
lib="$tree/usr/lib"
[[ -x "$tree/AppRun" && -x "$bin/$app" && -s "$tree/$app.desktop" && -s "$tree/$app.png" &&
   -d "$bin/assets" && ! -e "$bin/scene" && ! -e "$lib/$plugin" ]] || die 'Invalid extracted AppDir'
for soname in "${gl_names[@]}"; do
    [[ -s "$lib/$soname" ]] || die "Missing packaged GL dispatch library: $soname"
done
dependencies "$lib/libbg2e.so" >/dev/null
for binary in "$bin/$app" "$bin/plugins/$plugin"; do
    paths=$(patchelf --print-rpath "$binary")
    [[ -n "$paths" ]] || die "Missing relative search path: $binary"
    IFS=: read -r -a entries <<< "$paths"
    for entry in "${entries[@]}"; do
        [[ $entry == '$ORIGIN' || $entry == '$ORIGIN/'* ]] || die "External search path: $entry"
    done
    report=$(dependencies "$binary")
    engine=$(resolve libbg2e.so <<< "$report")
    [[ "$engine" -ef "$lib/libbg2e.so" ]] || die "$binary resolves the wrong engine: $report"
    echo "Runtime dependencies of $binary"
    printf '%s\n' "$report"
done
# Simulate immutable resources during the two package checks.
chmod -R a-w -- "$bin/library" "$tree/usr/scene" "$bin/assets" "$bin/shaders" "$bin/plugins"
