# 07 — Prepare shared distribution checks and Windows ZIP

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 06.

## Work

1. Build a reusable Release staging operation in the generated project for all packaging scripts. Validate the selected SDK again. Build only Player, its module and required runtime targets. Never rebuild the engine. Use a clean staging area and guard existing destinations. Package complete physical content without development links or absolute source dependencies.
2. Require the startup scene with all referenced resources, engine and application shaders and assets, the intended module, product metadata and license notices. Preserve relative paths. Exclude Composer, source, import libraries, SDK-only headers, CMake caches, unrelated modules and development layers. Check dependencies of dynamically loaded modules explicitly.
3. Adapt scripts/package_windows.ps1 and cmake/stage_engine_runtime.cmake to package the product executable, bg2e.dll and required redistributable DLLs at the root. Place the module under plugins/, with shaders/, assets/ and scene-config.json beside the executable and physical named scenes under scene/. Verify the runtime search path resolves one engine.
4. Produce a product-versioned architecture-specific ZIP and a build report with engine version, configuration and source provenance. Separate optional signing from packaging.

## Acceptance and handoff

Extract to a clean Windows path without the engine checkout or development SDK. Verify startup, module behavior, scene and physics, pause and exit. Exercise absent module dependency, broken scene, stale SDK and existing output. Record shared staging rules for the other packagers.

Update [progress](../progress.md) with evidence and pending checks. Next [step 08](step_08.md).
