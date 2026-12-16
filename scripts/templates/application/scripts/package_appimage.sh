#!/usr/bin/env bash
set -eu
exec bash "$(dirname "$0")/../cmake/sdk/PackageAppImage.sh" "$@"
