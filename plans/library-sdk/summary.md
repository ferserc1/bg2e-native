# Shared libraries in the application SDK

**Status — planned.** This plan covers implementation and verification. No implementation or test run is recorded here.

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
- Proposed implementation choices include a hidden generated group, stable generated IDs and a conservative reuse policy. Step 07 identifies the unresolved scope of cross-file deduplication. Keep the existing import path for ordinary external files until explicitly promoted to the catalog.
- Keep the existing public contracts unless a change is authorized. Review concrete public signatures and ABI impact before implementation. This plan grants no additional permission to change APIs, edit CMake files or compile. Follow the repository instructions for engine architecture, build permissions and release maintenance. The root `skills.md` mentioned in those instructions was absent during planning. Locate the applicable architecture reference before editing engine internals.
- On resumption, check the working tree and the relevant step against current source. Record completed work, any changed assumptions and outstanding verification in this index. Distinguish planned evidence from actual results.

## References

Read the [library specification](../../doc/libraries/specification.md), [library API](../../doc/api/db/Library.md), [drawable cache architecture](../../doc/architecture/drawable_caches_and_instances.md), [workspace architecture](../../doc/architecture/workspaces.md), [SDK maintenance rules](../../scripts/APPLICATION_SDK.md) and [existing SDK plan](../sdk/summary.md).
