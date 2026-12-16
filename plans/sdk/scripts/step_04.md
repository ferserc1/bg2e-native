# 04 — Import the native engine and deploy one module to both hosts

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 03.

## Work

1. Configure the external project to select OS, target architecture and requested configuration explicitly. Resolve each import directly from `sdk/platforms/<os>_<architecture>_<configuration>/`. Check the manifest against the directory name and project versions, including manually copied builds. Resolve multi-config imports per configuration, including Windows import libraries. Reject unavailable or stale selected slots with a precise Update or Add platform diagnostic. Allow valid single-config exports under multi-config generators. Recheck at build and packaging time to catch a changed checkout or stale CMake cache.
2. Import one shared bg2e target. Reuse the native SDK properties, ABI options, include ordering and MSVC runtime in scripts/templates/CMakeLists.txt.in and cmake/plugins.cmake. Adapt standalone_utils.cmake assumptions about root include, assets and shaders. Preserve link dependencies and runtime paths. Do not add a source engine target.
3. Define both hosts first. Use bg2e_add_plugin once with its single APP_TARGET and add complementary deployment dependencies for the other host without changing the existing helper API. Both hosts depend on module deployment, never link its implementation. Avoid target cycles. Provide a deployment target that external build tools can invoke without linking hosts.
4. For Windows and Linux share one writer per destination for the engine, module, shaders and assets. On macOS deploy the same built module to Contents/Resources/plugins in each bundle with appropriate dependency resolution to Contents/lib. Ensure a host rebuilt after a plugin-only change sees the current module even if it did not relink. Keep additional plugin dependencies outside the discovery directory.
5. Give Composer and the module access to shared/ headers. Compile editor/ sources only into Composer and connect the optional phase 2 registration hook. Support an empty extension directory. Preserve C++ RTTI and compatible build flags. Let normal header dependencies rebuild affected consumers when an interface changes. Player must run the same module independently of editor code.
6. Preserve target file names from generator expressions, configuration separation, copy-if-different behavior and safe removal of obsolete managed artifacts. Never put a second engine in plugins/.

## Acceptance and handoff

Build each host independently and both concurrently when authorized. Check no-op builds, component-only changes, host-only edits, new component files, missing native slots, switching configurations and paths with spaces. Verify plugin-only changes do not recompile or relink either host or rebuild bg2e. Verify editor-only changes rebuild Composer alone and shared header edits rebuild affected consumers. Record whether the second bundle is refreshed immediately or by its next host build.

Update [progress](../progress.md) with evidence and pending checks. Next [step 05](step_05.md).
