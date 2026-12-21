# Shared libraries in the application SDK

**Status — steps 01–11 implemented.** [Step 11](#step-11-verification) passed on macOS arm64 for the checks below. Other native platforms and the remaining manual checks are unverified.

## Step 01 handoff

The dependency runs from `db` to `lib`. The private [LibraryCodec](../../lib/src/bg2e/lib/LibraryCodec.hpp) copies and swaps catalog values, synchronizes matching trees in place and preserves authored resource references. The database still parses and writes JSON, validates metadata, emits warnings in traversal order, relocates dependencies and publishes the catalog. Public signatures and object layouts are unchanged.

[DetachedNodes](../../lib/src/bg2e/lib/DetachedNodes.hpp) detaches siblings in descending index order without expiring handles. If publication throws, its destructor restores the same objects in ascending index order using retained vector capacity. The session commits only after publication, invalidating handles recursively. The session still rejects nonempty groups.

Source review and whitespace checks only. The architecture references are [workspaces](../../doc/architecture/workspaces.md#shared-catalog-session) and the [catalog API](../../doc/api/db/Library.md). Root `skills.md` is absent. No build or test run. In step 03, check surviving addresses, descendant invalidation, warning order and deterministic serialization. The existing failed removal probe checks one handle. Extend it to verify sibling order and original handles after a failed noncontiguous removal.

## Step 02 handoff

The session selects [StandaloneEditStrategy](../../lib/src/bg2e/lib/StandaloneEditStrategy.hpp) through a private type alias. The strategy is stateless and adds no session or plan fields. It proposes names and package folders, decides eligibility from filesystem facts and constructs model nodes for import and recovery. The session still probes the destination filesystem, checks catalog ownership, rechecks destinations, stages packages and rolls back failed publication.

Composer now calls [PlatformTools::defaultLibraryPath()](../../doc/api/base/PlatformTools.md#defaultlibrarypath). This adds one exported static method and leaves object layouts unchanged. Updated Composer binaries require the updated engine. Creation and alternate sessions remain in Composer.

Source comparison confirmed the naming, folder, model construction, staging, icon, import commit and recovery logic matches the previous implementation after accounting for qualification and indentation. No build or test run. Step 03 should review package independence, collision behavior and read-only path lookup.

## Step 03 handoff

Reviewed the four [registered probes](03-refactor-coverage.md) and compared package layout and diagnostic expectations with the pre-refactor source at `0772a75b`. The widget and GPU replay probes already cover selection, editor integration, realized imports, export and history. Their assertions are unchanged.

- [library_round_trip](../../tests/db/library/src/main.cpp) now checks two independently extracted packages from the same textured BG2 after the source and catalog disappear, unchanged JSON on resave, warning details and order, and noncontiguous removal rollback with original addresses and handles.
- [composer_open_library](../../tests/draw/composer_library/open_library.cpp) now checks the public path and exercises the same private path calculation against a missing scratch Documents directory. It checks that lookup leaves the alternate session active and reopens the saved default after closing the alternate. Only scratch catalogs are opened.
- Source scans found no direct database references in library headers or implementations and no library namespace definitions in database sources. Whitespace checks passed. Compilation was not authorized. Run all four probes on a fresh build in [step 11](11-verification.md). No runtime comparison or test result is claimed.

## Step 04 handoff

The generated hosts select `SdkComposer`, `SdkPlayer` or `PackagedPlayer` before application initialization, plugin loading and package verification. Existing one-argument MainLoop calls remain standalone. The development locator is `bin/<slot>/library-location.txt`, relative to the deployment directory beside either executable or macOS app bundle. Packaged Player ignores this locator. Both modes pin the absolute path for the loop lifetime. Missing or invalid SDK catalogs fail startup without creation or fallback.

Composer uses the loop's edit session and rejects catalog switching. The SDK session selects shared publication at construction. Package planning stays common until step 07. Player retains a read-only snapshot. Readers call `librarySnapshot()->read()` for an independent tree and compare snapshot identity on the owning thread before accepting job results. Catalog snapshots do not freeze resource files. The approved MainLoop and LibraryEditSession layout changes require rebuilding the engine and all consumers together.

CMake changes under `scripts/sdk/`:

- `AdaptHosts.cmake` selects the mode for generated hosts and keeps verification errors noninteractive.
- `Project.cmake` seeds the empty 1.2 catalog and resource directory on Create. `StageScene.cmake` writes the development locator even without scene configuration.
- `Release.cmake` checks packaged mode and stages the catalog and resources so the verifier can start. Step 10 still owns full dependency checks, exclusions, migration and platform verification.
- `TestProject.cmake`, `TestMaintenance.cmake` and `TestRelease.cmake` cover generated startup, relative locations, preserved authored content and release layout.

Added scratch probes for missing and invalid catalogs, metadata isolation, publication, rollback and development lookup. Static source and whitespace review only. No builds or suite runs. Run these cases in step 11, including an unrelated working directory and missing locator. Step 09 still owns removal of catalog switching controls.

## Step 05 handoff

[LibraryResolver](../../lib/include/bg2e/db/LibraryResolver.hpp) captures a catalog snapshot and provides typed, case-sensitive ID lookup for nodes, BG2 files, prefab JSON and material modifiers. Document lookup accepts known SDK scene and catalog roots. Other documents require an explicit source snapshot for logical references. The scene loader, progress estimates, resource inspection, Composer, Player and the bake assembler pass the document context through the same resolution path.

The user specified that an explicitly linked `Drawable` stays an owner. Both owner and instance retain the authored `@library/` token for reference-only serialization and pass physical BG2 paths to the existing cache. The existing owner token and private instance state hold the reference without enlarging either component. Duplicate linked owners avoid writing an independent copy alongside the original. Ordinary paths, metadata and plugin strings retain their previous meaning.

No CMake changes in step 05. The existing recursive source glob includes the new resolver on reconfiguration. Added CPU cases for typed lookups, first complete matches, malformed IDs, containment, external source context, diagnostics and reference round trips. Static source and whitespace checks only. Run these cases in step 11. Step 06 still owns linked instance insertion, retry, complete saves and material differences. Use the explicit source resolver during prefab conversion in step 08.

## Step 06 handoff

SDK Composer validates the selected ID and captures the catalog snapshot during import. [BG2 placement](../../lib/src/bg2e/db/scene_bg2.cpp) creates an instance in the document cache from the first placement. Standalone and external imports keep their owner path. Explicit owners remain owners and complete saves export their editable geometry privately.

[Instance serialization](../../lib/src/bg2e/scene/DrawableInstanceComponent.cpp) retains the source context through retry and cloning and compares the authored appearance with the original definitions of the matching revision. [Complete saves](../../lib/src/bg2e/db/draw_resource_io.cpp) separate linked bindings before staging. Only private bindings publish BG2 paths or use baked export transforms. Linked replacements can stage local images. Standalone complete saves require known, resolved links and materialize them. Foreign catalog conversion remains part of step 08.

Extended the [Composer replay probe](../../tests/draw/composer_library/replay.cpp) for ownerless insertion, sampler and scalar differences, explicit removal, retry, clone, modifier replacement, mixed publication and standalone materialization. Source review and whitespace checks only. Run the probe and the remaining persistence and appearance scenarios in step 11. No CMake changes in step 06.

## Step 07 handoff

The [SDK strategy](../../lib/src/bg2e/lib/SharedEditStrategy.hpp) indexes addressable catalog models, reserves sibling IDs and manages the hidden `drawables` group. File identity follows the user's normalized full-path rule. Independent paths remain separate even for identical packages. A session remembers previously imported external paths and verifies candidate packages byte by byte, including dependencies. Only catalog paths and IDs survive reopening. Live uses require a document-scoped identity and revision.

The [shared transaction](../../lib/src/bg2e/db/SharedImport.cpp) handles explicit placements and prepared prefab packages. Step 08 should call `planPrefab`, convert a detached tree with `modelIdPaths()` in occurrence order and submit the document and local sidecars to `importPrefab`. See [SDK model registration](../../doc/api/db/Library.md#sdk-model-registration). Conversion, semantic prefab validation and insertion remain in step 08. The transaction verifies its session, catalog, files, revisions, generated paths and publication destinations. Failed publication removes new branches and packages.

The user authorized the ABI changes to LibraryImportPlan and LibraryEditSession. Rebuild the engine and consumers together. No CMake changes in step 07. Reconfigure before building so the existing recursive glob includes SharedImport.cpp. Extended the [library probe](../../tests/db/library/src/main.cpp) for paths, aliases, changed dependencies, live revisions, conflicts and rollback. Static review and whitespace checks only. Compilation and execution remain pending for step 11.

## Step 08 handoff

[LibraryPrefab](../../lib/include/bg2e/db/LibraryPrefab.hpp) supports external CPU conversion, live selection capture and detached instantiation. [Conversion](../../lib/src/bg2e/db/LibraryPrefab.cpp) maps each placement through the step 07 plan. It packages recognized sidecars and preserves component order and plugin data. [Live capture](../../lib/src/bg2e/db/draw_resource_io.cpp) retains cache jobs and stages one unbaked model per private identity. It leaves local transforms on placements and avoids document publication bookkeeping. Builders, nested prefab records and recognized unsupported node ID fields are rejected. Opaque plugin conventions still require provider-specific integration.

Composer and runtime use the same instantiation path. Each insertion strips source selections and node IDs before loading. The SDK import and selection menus and basic protection for recognized prefab sidecars were brought forward from step 09 so the feature can be used safely. Step 09 still owns switching controls, detailed catalog warnings, recursive dependency review, conservative cleanup and scene analysis. See the [API guide](../../doc/api/db/Library.md#sdk-prefabs).

Added CPU cases for five placements sharing two originals, repeated expansion, foreign remapping, fonts, plugins, malformed inputs and cleanup protection. Extended the Composer replay probe for live capture, independent materials and unchanged cache metadata. Static source checks only. No build or test run. No CMake changes in step 08. Reconfigure to pick up LibraryPrefab.cpp through the existing glob before step 11.

## Step 09 handoff

Composer omits catalog switching in SDK mode and guards command execution and history replay. The SDK toolbar has separate preferences. Insertion checks complete ID paths while runtime lookup preserves first-match behavior. The import choices, snapshot handoff and independent instance edits use the implementation from steps 06 and 08.

[Library review](../../doc/api/db/Library.md#resource-analysis-and-cleanup) checks registered prefabs, hidden entries and saved project scenes under `content/scene`. Renames and removals report broken or redirected links. Unsaved documents, custom search roots and runtime plugin lookups remain outside caller discovery. [Scene review](../../doc/api/db/SceneResourceManager.md#sdk-library-references) separates library files and excludes the active catalog tree from deletion. Incomplete SDK dependency scans block cleanup. Public analysis layouts changed, so rebuild consumers with the engine.

Extended the library, scene resource and standalone Composer probes. Static source checks only. No build or test run. No CMake changes in step 09.

## Step 10 handoff

[Release staging](../../scripts/sdk/Release.cmake) checks physical catalog files, version, node types, model paths, icons and material textures before building and after filtering. The [Player check](../../scripts/sdk/PackageCheck.hpp) registers the required plugin and runs the engine's read-only catalog review against the packaged scene tree. It follows hidden models, BG2 textures, prefab sidecars and logical scene links. Duplicate IDs remain warnings. Opaque plugin fields and dynamic lookups still require application-specific verification.

CMake changes in this step cover `Export.cmake`, `Maintenance.cmake`, `Release.cmake`, `LinuxRelease.cmake`, `MacOSRelease.cmake`, `TestMaintenance.cmake` and `TestRelease.cmake`. Existing host adaptation, baseline creation and locator staging from step 04 remain in place. The Windows ZIP check includes the empty resource directory. The extracted AppImage check makes the library read-only. No version changes.

See [migration](../../scripts/APPLICATION_SDK.md#shared-library-migration) and the [external Workshop example](../../doc/api/db/Library.md#external-sdk-example). Extended the SDK script fixtures and CPU library probe. Static CMake parsing, shell syntax, JSON example and whitespace checks passed. No builds, test suites or native package runs. PowerShell was unavailable. Step 11 owns runtime and relocation evidence.

## Step 11 verification

### Permanent example and fixes

Create now seeds [five unit primitives and an animated prefab](../../scripts/templates/application/README.md#try-the-starter-assets) at the user's request. This supersedes the empty initial catalog in step 10. Empty catalogs remain supported. Update and Add platform leave the project plugin and content alone. The XZ plane has zero thickness. The four solids span one unit on each axis.

The starter plugin registers Axis Rotate for both hosts. Its enum and three numeric properties are editable through reflection. Simulation restores the initial pose on stop. [ComponentRegistrar](../../doc/api/plugin/ComponentRegistrar.md#components-without-file-references) now lets a module declare a registered component free of file references. Inspection remains conservative after unload. Rebuild consumers against the updated library. No release version or public layout changed in this step.

The first generated BG2 files contained unused buffer capacity. The exporter now writes the payload length. Regenerating all five with the corrected engine reproduced the trimmed files byte for byte. The first native package check crashed in `PlatformTools::settingsPath` during headless UI destruction. Cleanup now saves preferences only for initialized UI. Added regression checks for the BG2 end block and windowless loop shutdown.

### Results on macOS 27.2.1, Apple M4 Max, Xcode generator

- Regenerated with `cmake -S . -B build-tests -G Xcode` after a stale build tree missed new source files. Ran `cmake --build build-tests --config Debug --target ALL_BUILD --parallel 12` and `ctest --test-dir build-tests -C Debug --output-on-failure --parallel 4`. All 116 enabled tests passed, including 47 GPU tests, all four step 03 probes and the eight named step 11 regressions. The manual keyboard and mouse test was disabled.
- [Starter integration](../../tests/draw/composer_library/sdk.cpp) loads the actual plugin, checks bounds and ownerless instances, shared geometry, reflection edits, cloning, axis motion and restoration. It saves twice, exports references, moves the content, reopens both scenes and the reference export, and checks dependency protection after unload. Library and Composer probes cover scratch standalone catalogs, package independence, ID resolution, import rollback, prefab expansion, history, mixed saves, replacement images, retry and stale cleanup rejection.
- A temporary Metal offscreen harness rendered three translated placements of one six-submesh cube with red, green and blue overrides. The 480 × 270 PNG files before and after reload were byte-identical. With the middle override removed, changing the original blue material to yellow changed the middle cube and preserved the two outer colors.
- Ran `cmake -DVULKAN_SDK=… -P scripts/sdk/Test<case>.cmake` for Project, Maintenance, Payload, Release, Import and MacRuntime in scratch space. All passed. `TestMacRelease.cmake` also passed with the built project root and `macos_arm64_Release` slot.
- Used `create_application_project.sh --configuration Release`, `update_application_project.sh --mode update --configuration Release` and `--mode add-platform --configuration Debug` outside the checkout. SHA-256 inventories of content and plugin sources matched across maintenance. Add platform retained Release. Rebuilt `bg2e_player` and `bg2e_composer` in Release. The extended project had two scenes with private decoration, two prefabs sharing a textured door at `meshes/panel.bg2`, three differently styled windows per assembly, replacement images and the starter animation. The temporary plugin instantiated a prefab and resolved a material by ID at registration.
- Both hosts launched from an unrelated directory before and after moving the project. Plugin logs showed the same relocated catalog resources in both. Ran `bash scripts/package_macos.sh --destination …` from the generated project. The unsigned ZIP passed its built-in check. Extracted elsewhere and launched the product with an isolated home and no Vulkan SDK environment variable. The scene and catalog inventories matched authored files, with no development locator. The release tree was unchanged after launch. Repeated `--bg2e-verify-package` with a missing catalog, invalid JSON and a missing cone. All three failed with paths. Removing the second prefab entry or moving the second scene aside preserved startup and runtime-only lookup.

### Limits and build changes

Window launches were timed smoke checks. Manual interaction in Composer, a full joint and baked-map authoring pass, and testing on a separate clean machine remain unverified. No Linux, AppImage or Windows host was available for native runs. No signing or notarization was attempted.

`scripts/sdk/Project.cmake` seeds the shared plugin and checks the supplied assets without adding an unused placeholder to the populated resource folder. `TestProject.cmake` and `TestRelease.cmake` cover seeded content and empty catalog support. `tests/CTestSuite.cmake` builds an isolated starter module and registers the integration test.

## Scope

A standalone document owns its resources. Existing standalone library packages must remain usable by web clients that extract a single model with its dependencies. An SDK application owns one portable library shared across all its scenes. Deleting a scene must leave every other scene and every runtime lookup intact.

## Implementation order

Work in order. Each linked file describes one unit of work. Complete the behavior-preserving refactor before enabling SDK behavior.

| Step | Work | Expected outcome |
| --- | --- | --- |
| [01](01-library-boundary.md) | Remove reverse dependencies | Catalog internals no longer know about database types |
| [02](02-edit-strategy.md) | Extract the standalone strategy and default path | One persistent session in db delegates library policy to lib |
| [03](03-refactor-coverage.md) | Review regression coverage | Reuse existing probes and fill only demonstrated gaps |
| [04](04-mode-and-location.md) | Select mode and locate the catalog | Both SDK hosts use project content during development |
| [05](05-reference-resolution.md) | Resolve logical references | Plugins, scenes and tools share typed catalog lookup |
| [06](06-instances-and-save.md) | Load and persist linked instances | Scene saves preserve geometry links and local appearance |
| [07](07-sdk-imports.md) | Register shared geometry | SDK imports reuse originals and publish atomically |
| [08](08-prefabs.md) | Create and instantiate prefabs | Live subtrees and external documents use the same conversion |
| [09](09-composer-and-analysis.md) | Integrate Composer and resource review | Fixed catalog, explicit import choices and safe cleanup |
| [10](10-sdk-distribution.md) | Complete tooling, packaging and documentation | Relocatable releases include all runtime resources |
| [11](11-verification.md) | Run final verification | Record regression, integration and platform evidence |

After step 03, complete steps 04–10 before executing the final checks. Write or extend fixtures alongside the work and collect scenarios for step 11. No per-step builds or test runs are required during feature development. The optional refactor checkpoint is the only intermediate test window.

## Behavior contract

| Operation | Standalone, the default | SDK, explicitly selected at startup |
| --- | --- | --- |
| Startup catalog | User Documents, then optional alternate libraries | Fixed project or packaged catalog |
| Library editing | Preserve individual packages, even with repeated files | Reuse registered models and create missing originals under the root group `drawables` |
| Insert a library BG2 | Existing Drawable import | DrawableInstance referencing a library ID path |
| Prefabs | Preserve existing document import and library behavior | Expand the tree on insertion and preserve model links |
| Complete scene save | Existing self-contained export | Keep library links and package private resources locally |
| Apply a material modifier | Existing behavior | Persist the resulting instance appearance. Local copies of replacement textures are allowed in v1 |
| External file access | Existing dialogs and manual loads | Still available independently of the fixed catalog |

Keep library format 1.2 and `ModelNode` for both BG2 and prefab JSON. Treat the ID path, catalog-relative `file` and resolved path as three distinct values. Use only catalog nodes after `@library/`. Never reference another scene's private files. Keep engine assets, application assets and private scene resources separate from shared library content.

## Architecture and scope

- `bg2e::db` depends on `bg2e::lib`. Keep `db::LibraryEditSession` as the persistent coordinator. Put both editing strategies and logical decisions in `lib`. The loader and scene writer must work without an editing session.
- The application owns the catalog lifetime. Each document may keep its own DrawableCache. Cross-scene GPU residency, live prefab synchronization, live modifier inheritance and selective release pruning are outside v1.
- Step 07 uses a hidden generated group, stable generated IDs and full-path reuse. Keep the existing import path for ordinary external files until explicitly promoted to the catalog.
- Keep the existing public contracts unless a change is authorized. Review concrete public signatures and ABI impact before implementation. The user explicitly authorized adding methods and classes to the engine API throughout this plan. The user also authorized necessary CMake edits throughout the plan. Report the CMake files and changes after every step, including when none changed. ABI changes to MainLoop and LibraryEditSession in step 04 and LibraryImportPlan and LibraryEditSession in step 07 were explicitly approved. Other existing contract changes and compilation still require authorization. Follow the repository instructions for engine architecture, build permissions and release maintenance. The root `skills.md` mentioned in those instructions was absent during planning. Locate the applicable architecture reference before editing engine internals.
- On resumption, check the working tree and the relevant step against current source. Record completed work, any changed assumptions and outstanding verification in this index. Distinguish planned evidence from actual results.

## References

Read the [library specification](../../doc/libraries/specification.md), [library API](../../doc/api/db/Library.md), [drawable cache architecture](../../doc/architecture/drawable_caches_and_instances.md), [workspace architecture](../../doc/architecture/workspaces.md), [SDK maintenance rules](../../scripts/APPLICATION_SDK.md) and [existing SDK plan](../sdk/summary.md).
