#!/usr/bin/env bash
set -eu
umask 077
here=$(cd -- "$(dirname -- "$0")" && pwd -P)
command -v cmake >/dev/null || { echo "CMake 3.23 or newer is required" >&2; exit 3; }
status=$(mktemp "${TMPDIR:-/tmp}/bg2e-status.XXXXXXXX") || exit 3
trap 'rm -f -- "$status"' EXIT
if cmake -P "$here/sdk/Update.cmake" -- "$status" "$@"; then
    exit 0
fi
code=$(cat "$status")
case "$code" in
    2|3|4|5|6|7|8) exit "$code" ;;
    *) exit 3 ;;
esac
