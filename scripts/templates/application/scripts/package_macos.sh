#!/bin/bash
set -eu
exec bash "$(dirname "$0")/../cmake/sdk/PackageMacOS.sh" "$@"
