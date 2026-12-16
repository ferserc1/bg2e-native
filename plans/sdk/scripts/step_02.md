# 02 — Build and export a clean native SDK

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 01.

See the [Composer regression and SDK handoff](../composer/validation.md#native-sdk-export).

## Work

1. Reuse the native generator selection and isolated output approach in package_linux.sh, package_macos.sh and package_windows.ps1. Reuse the engine-only target from update_libraries.*. Create separate private builds and PRODUCT_DIR locations for Debug and Release by default. When a configuration is specified, prepare only that one. Avoid cached IDE trees, existing bin products, examples and unrelated applications. Verify actual shader target dependencies and explicitly request missing producers if necessary.
2. Read root version.json through the phase 1 reader before building. Validate inputs and check for source changes during the build. Do not mix outputs from different revisions. Record Git provenance without comparing it to other platforms. Document release source discipline and local development builds.
3. Export common headers including bg2e.hpp, public version header, engine assets, required third-party notices and reusable helpers. Keep generated bg2e/plugin/BuildConfig.hpp and bg2e-sdk.cmake paired with each native library. Ensure the native include root precedes any shared fallback. Verify no absolute build paths are required.
4. Collect Windows bg2e.dll and bg2e.lib, Linux libbg2e.so or macOS libbg2e.dylib plus required runtime files. Preserve draw/ and bake/ shader trees and nested paths, including SPIR-V and macOS Metal libraries. Validate canonical shader samples against current creator checks and verify exported files before publishing.
5. Assemble each complete `sdk/platforms/<os>_<architecture>_<configuration>/` directory with lib/, include/, shaders/, bg2e-sdk.cmake and build-info.json for manual transfer. Use a single directory name directly below platforms/. Clean only owned temporary files on failure. Never update the destination until all selected configurations pass preflight.

## Acceptance and handoff

Verify each native export from an empty product directory. Check for missing shader, manifest, paired header, import library, toolchain failure and interrupted build. Confirm a failed export leaves the old project untouched. Record actual generator-specific product locations.

Update [progress](../progress.md) with evidence and pending checks. Next [step 03](step_03.md).
