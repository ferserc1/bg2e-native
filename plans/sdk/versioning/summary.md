# Phase 1 — Versioning

**Entry** Read the [master plan](../summary.md) and [handoff](../progress.md). This is one implementation unit. CMake edits necessary for this phase have explicit permission. Follow the reviewed public API and loader policy below.

## Inventory and migration baseline

- Root CMakeLists.txt currently constructs 3.0.0 from MAJOR, MINOR and RELEASE. lib/CMakeLists.txt feeds private MAJOR, MINOR and PATCH definitions into lib/src/bg2e/version.cpp. cmake/git_commit.cmake generates GitCommit.hpp per configuration. Preserve provenance, including the unknown fallback, and build type.
- lib/include/bg2e/version.hpp exports Version and getVersion(). The only direct runtime caller found in repository-owned code is lib/src/bg2e/ui/AboutWindow.cpp. Composer uses that shared dialog and does not set a custom version string. Update the caller and the About API reference during implementation.
- lib/include/bg2e/plugin/Sdk.hpp currently declares SDK 0.1.0 and integer contract 1. PluginManager.cpp compares SDK text as well as descriptor size, contract and native ABI data. Inspect cmake/plugins.cmake, PluginBuildConfig.hpp.in, PluginSdk.cmake.in and the source fallback header together. Existing standalone creators and updaters must continue to export usable headers.
- Inventory other version literals, consumers, probes and documentation. Record any public macro or descriptor compatibility impact before editing. Avoid unrelated package renaming.

## Authoritative release data

Create version.json at the engine repository root. Require exactly one object for each of engine, sdk and plugins, each with numeric major, minor and patch. Validate missing keys, wrong types, negative or fractional values, overflow and malformed JSON with a field-specific diagnostic. Use a single shared CMake reader available to scripts in script mode. Use the existing CMake minimum. Reconfigure on file changes. Do not parse the JSON separately with shell regular expressions.

| Object | Meaning | Migration decision |
|---|---|---|
| engine | Public engine release and part of the platform admission record | Start from the actual current version. The example 3.1.13 is illustrative. Account for the public API and ABI break in the engine release decision. |
| sdk | Project generation, maintenance and packaging tools | Keep the current pre-1.0 release during development. Publish 1.0.0 after phase 3 acceptance. |
| plugins | Engine plugin API contract | Represent existing major 1 as 1.0.0 before new features. Set 1.1.0 at final validation only. |

The [implementation freeze](../summary.md#version-freeze-during-implementation) takes precedence until production.

Keep plugin authors' own product versions and the final application's version separate. A single release may affect multiple objects. Apply the highest required increment once per affected object and reset lower fields. Internal fixes, optimizations and shader-only changes require patch at engine release, compatible API additions require minor, incompatible public API or behavior changes require major. Require a fresh release number for any released engine code, compiled dependency or shader change. Never republish different engine sources under an existing release. Changes solely to docs, examples or hosts do not require an engine bump. Review persisted scene compatibility separately.

## Implementation sequence

1. Feed validated fields into CMake project versions, preserving any needed legacy RELEASE mapping during migration. Generate an installed public version header from these values, with deterministic content and no rewrites on unchanged input. Make it available before compilation to the engine, applications and modules, including imported SDK users. Keep configuration-specific data out of common headers. Check all header-copy and install paths, including both legacy script families. Avoid stale fallback definitions.
2. Replace `getVersion()` with `getEngineVersion() noexcept` and add `getSDKVersion() noexcept` and `getPluginAPIVersion() noexcept`. Export all three as functions returning `Version` by value from the loaded engine library. Reduce `Version` to its existing integer `major`, `minor` and `patch` members. Export `getVersionCommit() noexcept` and `getBuildType() noexcept`, returning `const char*` to static, null-terminated strings owned by the loaded library. Preserve the existing `unknown` commit fallback and `debug` / `release` values. Document the source and ABI break, require rebuilding consumers, and check symbol exports and umbrella headers.
3. Migrate the shared `AboutWindow` to show separate Engine, SDK and Plugin API versions by default, with the build type and Git commit shown as engine build metadata. Preserve the existing custom version display through `setVersion()`, including restoring the defaults with an empty string. Verify Composer through the shared dialog and migrate any other direct callers found during implementation.
4. Keep the loader's exact SDK string comparison. Derive the existing integer contract check from `plugins.major`, expose minor and patch through the public query, and preserve the descriptor layout and SDK string meaning. Keep descriptor size, ABI options, compiler, runtime, standard library and native diagnostics. The project workflow uses matching release records and rebuilt consumers. The loader's SDK and contract checks alone do not guarantee arbitrary binary interchange.
5. Export the version record for project tooling. Compare each of the engine, SDK and plugin API triples with its counterpart in the project's release record when adding platform builds. Send any release mismatch through Update. Keep Git, timestamps and source hashes as provenance and native profile diagnostics independent. The scripts cannot recognize an unpublished edit that reused a version number.

## Documentation and acceptance

Update AGENTS.md, README.md, doc/architecture/build_and_distribution.md, doc/api/plugin/Sdk.md, reference.md, CMake.md and lifecycle/quick-start notes as affected, cmake/PLUGINS.md, scripts/PACKAGING.md and applicable C++ API and About documentation. Include release ownership, examples for each increment, a release checklist, toolchain rebuild policy and old project migration. Use English.

- Check fresh and incremental configuration, malformed records, version-only edits and absence of Git. Verify values in CMake, generated and installed headers, SDK consumers, runtime queries and About. Verify migrated callers compile when builds are authorized. Check the three default About version lines and the custom version display.
- Exercise matching release records and a mismatch in each of the three triples when adding a platform. Verify that a different commit alone is accepted. At plugin load, verify exact SDK mismatch rejection, the existing integer contract check, malformed descriptor rejection and incompatible ABI rejection. Test a legacy host and module or explicitly record unsupported pairs.
- Record outcomes and outstanding native checks in [progress](../progress.md). The successor is [Composer step 01](../composer/step_01.md) after the user's review.
