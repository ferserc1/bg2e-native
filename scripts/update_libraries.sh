#!/bin/bash
#
# update_libraries.sh
#
# Builds the bg2e library with CMake and updates the bg2e headers and
# current-platform library in a standalone project previously created with
# create_standalone_project.sh.
#
# The build reuses the per-configuration build-scripts/ cache shared with the
# application SDK and packaging scripts, isolated from IDE build trees.
#
#
# Usage:
#   ./scripts/update_libraries.sh [--clean-build] <standalone_project_path> Debug|Release
#

set -e

die() {
    echo "ERROR: $1" >&2
    exit 1
}

info() {
    echo "  $1"
}

clean_build=OFF
if [ "${1:-}" = "--clean-build" ]; then
    clean_build=ON
    shift
fi

if [ "$#" -ne 2 ]; then
    echo "Usage: $0 [--clean-build] <standalone_project_path> Debug|Release"
    exit 1
fi

BUILD_CONFIG="$2"
case "${BUILD_CONFIG}" in
    Debug|Release) ;;
    *) die "Configuration must be Debug or Release." ;;
esac

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

[ -d "$1" ] || die "Standalone project directory does not exist: $1"
TARGET_PATH="$(cd "$1" && pwd)"

case "${TARGET_PATH}" in
    /|"${REPO_ROOT}")
        die "Refusing unsafe target path: ${TARGET_PATH}"
        ;;
esac

case "$(uname -s)" in
    Linux*)
        CURRENT_PLATFORM="linux"
        LIBRARY_NAME="libbg2e.so"
        ;;
    Darwin*)
        CURRENT_PLATFORM="macos"
        LIBRARY_NAME="libbg2e.dylib"
        ;;
    *)
        die "This script only supports Linux and macOS. On Windows, use update_libraries.ps1"
        ;;
esac

VULKAN_SDK="${VULKAN_SDK:-}"
[ -d "${VULKAN_SDK}" ] || die "Set the VULKAN_SDK environment variable to a valid Vulkan SDK directory."

command -v cmake >/dev/null 2>&1 || die "Required command not found: cmake"

BUILD_DIR="${REPO_ROOT}/build-scripts/${BUILD_CONFIG}"
PRODUCT_DIR="${BUILD_DIR}/products"
SOURCE_LIBRARY="${PRODUCT_DIR}/${LIBRARY_NAME}"

SOURCE_INCLUDE_DIR="${REPO_ROOT}/lib/include"
TARGET_INCLUDE_DIR="${TARGET_PATH}/include"
TARGET_LIBRARY_DIR="${TARGET_PATH}/lib/${CURRENT_PLATFORM}"

[ -f "${SOURCE_INCLUDE_DIR}/bg2e.hpp" ] || die "Cannot find bg2e.hpp at ${SOURCE_INCLUDE_DIR}/bg2e.hpp"
[ -d "${SOURCE_INCLUDE_DIR}/bg2e" ] || die "Cannot find bg2e headers at ${SOURCE_INCLUDE_DIR}/bg2e"

# These files and directories identify the expected standalone project layout.
[ -f "${TARGET_PATH}/CMakeLists.txt" ] || die "Target does not look like a standalone project: missing CMakeLists.txt"
[ -f "${TARGET_PATH}/cmake/standalone_utils.cmake" ] || die "Target does not look like a generated standalone project: missing cmake/standalone_utils.cmake"
[ -d "${TARGET_INCLUDE_DIR}" ] || die "Target does not contain an include directory"
[ -d "${TARGET_LIBRARY_DIR}" ] || die "Target does not contain lib/${CURRENT_PLATFORM}"

echo "bg2e Standalone Library Updater"
echo "================================"
info "Repository:    ${REPO_ROOT}"
info "Target:        ${TARGET_PATH}"
info "Platform:      ${CURRENT_PLATFORM}"
info "Configuration: ${BUILD_CONFIG}"
info "Build dir:     ${BUILD_DIR}"
echo ""

echo "Configuring and building bg2e (${BUILD_CONFIG})..."
cmake "-DVULKAN_SDK=${VULKAN_SDK}" "-Dconfiguration=${BUILD_CONFIG}" \
    "-Dclean_build=${clean_build}" -P "${SCRIPT_DIR}/sdk/BuildEngine.cmake"

[ -f "${SOURCE_LIBRARY}" ] || die "Build finished but the library was not found at ${SOURCE_LIBRARY}"

SOURCE_SHADERS="${PRODUCT_DIR}/shaders"
for stage in draw/raster/gbuffer.frag.spv bake/uv_surface/surface.frag.spv; do
    [ -f "${SOURCE_SHADERS}/${stage}" ] || die "Build finished without required shader: ${stage}"
done
if [ "${CURRENT_PLATFORM}" = "macos" ]; then
    for stage in draw/raster/gbuffer.frag.metallib bake/uv_surface/surface.frag.metallib; do
        [ -f "${SOURCE_SHADERS}/${stage}" ] || die "Build finished without required Metal shader: ${stage}"
    done
fi

SOURCE_SDK="${PRODUCT_DIR}/sdk"
[ -f "${SOURCE_SDK}/include/bg2e/plugin/BuildConfig.hpp" ] || die "Build did not produce the paired plugin SDK header"
[ -f "${SOURCE_SDK}/include/bg2e/VersionConfig.hpp" ] || die "Build did not produce the paired version header"
[ -f "${SOURCE_SDK}/bg2e-sdk.cmake" ] || die "Build did not produce the paired plugin SDK manifest"
[ -f "${SOURCE_SDK}/version.json" ] || die "Build did not produce the paired version record"

echo "Updating engine headers..."
rm -rf "${TARGET_INCLUDE_DIR}/bg2e"
cp "${SOURCE_INCLUDE_DIR}/bg2e.hpp" "${TARGET_INCLUDE_DIR}/bg2e.hpp"
cp -R "${SOURCE_INCLUDE_DIR}/bg2e" "${TARGET_INCLUDE_DIR}/bg2e"

echo "Updating pre-compiled library..."
cp "${SOURCE_LIBRARY}" "${TARGET_LIBRARY_DIR}/${LIBRARY_NAME}"

echo "Updating paired engine shaders and CMake helper..."
mkdir -p "${TARGET_PATH}/shaders"
for tree in draw bake; do
    rm -rf "${TARGET_PATH}/shaders/${tree}"
    cp -R "${SOURCE_SHADERS}/${tree}" "${TARGET_PATH}/shaders/${tree}"
done
cp "${REPO_ROOT}/cmake/standalone_utils.cmake" "${TARGET_PATH}/cmake/standalone_utils.cmake"
cp "${REPO_ROOT}/cmake/plugins.cmake" "${TARGET_PATH}/cmake/"
cp "${REPO_ROOT}/cmake/PLUGINS.md" "${TARGET_PATH}/cmake/"
mkdir -p "${TARGET_PATH}/licenses/jolt"
cp "${REPO_ROOT}/lib/third_party/jolt/LICENSE" "${TARGET_PATH}/licenses/jolt/"
mkdir -p "${TARGET_PATH}/doc/api/plugin"
cp "${REPO_ROOT}/doc/api/plugin/unloading.md" "${TARGET_PATH}/doc/api/plugin/"
cp "${REPO_ROOT}/cmake/stage_engine_runtime.cmake" "${TARGET_PATH}/cmake/"
cp "${REPO_ROOT}/cmake/Versions.cmake" "${TARGET_PATH}/cmake/"
cp "${SOURCE_SDK}/bg2e-sdk.cmake" "${TARGET_PATH}/cmake/"
cp "${SOURCE_SDK}/version.json" "${TARGET_PATH}/cmake/"
cp "${SOURCE_SDK}/include/bg2e/plugin/BuildConfig.hpp" "${TARGET_INCLUDE_DIR}/bg2e/plugin/"
cp "${SOURCE_SDK}/include/bg2e/VersionConfig.hpp" "${TARGET_INCLUDE_DIR}/bg2e/"

echo ""
echo "Standalone project libraries updated successfully."
