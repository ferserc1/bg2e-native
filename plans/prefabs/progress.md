# Prefab implementation progress

## Resume here

- State — IMPLEMENTED_PENDING_VERIFICATION
- Current — None
- Last completed — [Step 10](step_10.md)
- Next action — When native compilation is explicitly authorized, follow the [verification guide](../../tests/db/prefabs/README.md) using disposable packages. Record actual results here and set COMPLETE only after the remaining checks pass.
- Partial work or blockers — All ten implementation steps are in place. Repository instructions require an explicit request to compile. No native execution is claimed.
- Pending verification — Run the two standalone programs and four engine probes for steps 02–08, including the optional SDK capture case. Exercise the step 09 Composer dialogs, selection, overwrite, warnings, Escape, stale jobs, shutdown, undo/redo and camera/player retention. Repeat the move and full scene reopen in a fresh process without source assets or catalog. Check the existing scene, model, draw resource and SDK workflows listed in the verification guide.

## Handoff rules for every agent

1. Read this file before implementation. Follow the current link, review the summary and repository guidance, then inspect the working tree and the last log entry. Preserve unrelated edits. Reconcile any difference between recorded progress and actual files before continuing.
2. Mark the current step IN_PROGRESS before changes. If already IN_PROGRESS, resume the recorded action within that step. If BLOCKED, check whether the recorded cause has been resolved. Never infer completion from a file's existence.
3. **After implementing each step, update this file immediately, before starting another step or ending the session.** Append a dated log entry using the fields below, mark the row complete, update Last completed, point Current at the next unfinished step, set READY and write its first concrete action. Continue within the user's requested scope.
4. If interrupted or blocked, keep Current on the same step. Record IN_PROGRESS or BLOCKED, the partial changes, precise remaining action and any prerequisite. Keep outstanding checks visible across handoffs. A skipped build is never a passing test. Distinguish implemented work from verified behavior.
5. For corrections, append a new entry and reopen the affected step if necessary. Preserve previous evidence. After step 10 set Current to None and state to COMPLETE if verified or IMPLEMENTED_PENDING_VERIFICATION if checks remain. List exactly what remains and how to verify it.

## Checklist

- [x] [01 — Contract and fixture](step_01.md)
- [x] [02 — Paths and document IO](step_02.md)
- [x] [03 — Geometry codec](step_03.md)
- [x] [04 — Subtree capture](step_04.md)
- [x] [05 — Package save](step_05.md)
- [x] [06 — CPU load](step_06.md)
- [x] [07 — Resource binding](step_07.md)
- [x] [08 — Staged operations](step_08.md)
- [x] [09 — Composer](step_09.md)
- [x] [10 — Verification and documentation](step_10.md)

## Implementation log

Append entries here. Include date, step, outcome, changed paths, decisions relevant to later steps, actual checks and results, unverified items, and the next concrete action. Include a commit ID only if a commit actually exists.

### 2026-12-24 — Step 01 complete

Added the [format reference](../../doc/api/db/PortablePrefabFormat.md), DB index link and two camera-free fixtures in [Triangles](../../doc/api/db/fixtures/Triangles/Triangles.bg2prefab) and [Anchor](../../doc/api/db/fixtures/Anchor/Anchor.bg2prefab). Node IDs and drawable IDs are separate. Matrices use 16 column-major numbers. For node world W, the owner uses W × current drawable × current local submesh. Instances inherit W × original drawable × original local submesh, or use W × explicit combined override. Full owner materials remain independent of original defaults. Instance patches inherit omitted properties, clear texture slots with null and may override individual sampler settings.

Node.js independently parsed both files, checked nine Base64 buffers with Float32Array and Uint32Array, verified 44 material keys for each full untextured record, checked the three world positions, roughness and tracing values, and confirmed no model or library dependencies. Local documentation links and git diff --check passed. No build or native import was performed. Next implement step 02 using both packages as valid document inputs.

### 2026-12-24 — Step 02 implemented

Added [prefab.hpp](../../lib/include/bg2e/db/prefab.hpp), the DB umbrella include, [prefab.cpp](../../lib/src/bg2e/db/prefab.cpp), [API notes](../../doc/api/db/PortablePrefabFormat.md#c-representation-io) and a [standalone probe](../../tests/db/prefabs/probe.cpp). The private strict JSON reader reports duplicate keys for prefab rejection while retaining last-value semantics for existing callers. Paths accept the same-name directory or document. Save inspection distinguishes invalid, new, empty, existing and unrelated targets. Raw writing publishes only the document. Use a separate package transaction in step 05. Progress is synchronous. Unknown components retain the usual JsonNode float32 precision.

Traced all three save selections, camera-free directory and file reads, mismatches, links, nonempty unrelated directories and unsupported versions through the code. Independently checked both fixture envelopes and unique keys with Python. Checked declarations, definitions, probe references, license headers, whitespace and unchanged legacy scene and SDK files. git diff --check passed. No compilation or CMake changes. When a build is authorized, link the probe against the updated engine and run `prefab_probe EXISTING_SCRATCH_DIRECTORY doc/api/db/fixtures` from the repository root. Link checks depend on OS support. Next implement step 03.

### 2026-12-24 — Step 03 implemented

Added [private geometry helpers](../../lib/src/bg2e/db/PrefabGeometry.hpp), [CPU codec](../../lib/src/bg2e/db/PrefabGeometry.cpp) and a [standalone geometry probe](../../tests/db/prefabs/geometry.cpp). encodePrefabGeometry returns ordered submesh objects containing only buffers. Step 04 adds appearance fields. The writer emits both engine UV sets. The reader copies UV0 for absent UV1, rebases indices and uses GenTangentsModifier. The optional phase callback returns false to cancel. Progress is local to each submesh and phase, with a final whole-mesh tangent phase. Both paths publish output only on success.

An independent JavaScript model exposed reversed Base64 padding counts. Corrected the encoder and covered both padding cases in the probe. The repeated comparison against Node.js Base64 passed for 512 word lengths, nine typed fixture buffers, five malformed inputs and two submeshes sharing source vertices. Python checked six probe vectors. Source headers, whitespace, git diff --check and unchanged BG2 and glTF sources passed inspection. These checks do not execute C++. No CMake changes or compilation. When authorized, build the geometry probe with lib/src on the include path and PrefabGeometry.cpp alongside the probe, linking bg2e for document and JSON support. Run it with doc/api/db/fixtures/Triangles as its only argument. Native cancellation, failure recovery, tangents and round trips remain unverified. Next implement step 04.

### 2026-12-24 — Step 04 implemented

Added [capture and snapshot types](../../lib/src/bg2e/db/PrefabCapture.hpp), [implementation](../../lib/src/bg2e/db/PrefabCapture.cpp) and [capture probe](../../tests/db/prefabs/capture.cpp). The private scene writer bridge in draw_resource_io.cpp reuses prepared representations and scoped material restoration for text and primitives. InstanceAppearance.hpp and DrawableInstanceComponent.cpp share the existing full material writer with capture. DrawableCache.cpp now retains original authored tracing with original transforms and history. DrawableUsage.hpp grants private access through DrawableCaptureState.hpp without changing any public methods or object layout.

At a stopped boundary call capturePrefab with the final package directory as base. It returns a detached tree and original appearance records, CPU mesh copies and pending material images. encodePrefabSnapshot attaches geometry without accessing live engine data. Step 05 must resolve snapshot.images keys wherever material sources appear, handle files, procedural snapshots and retained GPU pixels on the appropriate thread, and package ordinary component references relative to snapshot.base. Never publish unresolved keys. Keep GPU image ownership and release on the owning thread. Geometry progress is per resource. Complete package publication remains pending.

Inspected collection before emission, ownerless and independent resource paths, linked model handling, lease lifetime, original versus current transforms and material patching. Static checks covered headers, includes, whitespace, no BG2 or disk writes in capture, worker isolation and tracing propagation on registration, replacement, refresh and history restore. git diff --check passed. No build, CMake edits or native execution. When authorized, run bg2e::db::tests::runPrefabCaptureProbe in an engine-side test harness with a stopped initialized engine, a nonexistent destination and a realized SDK model node. This covers zero-scale recovery, instances before owners, independent copies, image references, cache leases, failure and cancellation. Runtime behavior remains unverified. Next implement step 05.

### 2026-12-24 — Step 05 implemented

Added the two synchronous savePrefab overloads in [prefab.hpp](../../lib/include/bg2e/db/prefab.hpp), the [private transaction](../../lib/src/bg2e/db/PrefabPackage.hpp), [implementation](../../lib/src/bg2e/db/PrefabPackage.cpp), staged JSON writing in prefab.cpp, [save notes](../../doc/api/db/PortablePrefabFormat.md#saving-a-complete-package) and a [package probe](../../tests/db/prefabs/package.cpp). Scene saves and raw document replacement rules are unchanged.

Use one PrefabPackage per operation with a persistent SceneSaveReport. Call begin, capturePrefab with package.base(), prepareImages on the owning thread, stage on detached data, then commit. Step 08 should integrate the private cancellation predicate and refine the synchronous five-phase progress for staged work. Only published packages report completion. The previous directory stays under the unique sibling workspace until publication succeeds or rollback restores it. A failed rollback leaves that workspace intact and reports the recovery path. Inventory checks compare names, sizes and write times. They are not a concurrent writer lock.

Known component fields and declared fileless plugins are supported. Unknown dependency semantics fail export. This does not change the permissive import planned for step 06. EnvironmentCapture output directories must be empty or package-relative. Generated pixels use PNG or HDR. Canonical filesystem sources share a copy and existing package subpaths take precedence over new names.

git diff --check and static checks of headers, whitespace, balanced delimiters and absence of new throws passed. An independent Python simulation in a disposable directory verified first publication, deduplication, collisions, missing input, cancellation before publication, restoration on a failed second rename, nested reuse and stale file removal. It did not execute the C++ implementation. No compilation or CMake changes. When authorized, run bg2e::db::tests::runPrefabPackageProbe with an existing scratch directory and doc/api/db/fixtures from an engine-side harness. Native IO, GPU and procedural exports, progress and cancellation, failure recovery and end-to-end round trips remain unverified. Next implement step 06.

### 2026-12-24 — Step 06 implemented

Added the CPU loadPrefab overload in [prefab.hpp](../../lib/include/bg2e/db/prefab.hpp), [private import data](../../lib/src/bg2e/db/PrefabImport.hpp), [implementation](../../lib/src/bg2e/db/PrefabImport.cpp), [shared path checks](../../lib/src/bg2e/db/PrefabPaths.hpp) used by PrefabPackage.cpp, [API notes](../../doc/api/db/PortablePrefabFormat.md#loading-a-cpu-subtree) and [engine-side probe](../../tests/db/prefabs/import.cpp). Node.hpp and Node.cpp share the private traversal and UUID generator between scene and prefab loading. DrawableInstanceComponent.hpp grants private access to pending appearance. Public component signatures, object layouts, ordinary scene path resolution and SDK library imports are unchanged.

preparePrefab owns the CPU candidate and never queries component factories. constructPrefab consumes it on the owning thread. The private PrefabRoot subclass is the authored root. It stores base, typed resources with original and optional owner appearances, weak placements and the original-to-fresh node ID map. Component fields nodeId, targetNodeId, sourceNodeId and nodeIds follow the names recognized by LibraryPrefab.cpp. Unknown types skip remapping. Document camera and player selections are ignored. Step 07 must bind each retained resource once per insertion, including ownerless groups. Validate weak placements, preserve original tracing and use the pending instance overlay once. Release pending CPU data after successful binding. Do not send unbound components through the ordinary filesystem loader.

git diff --check and static checks of headers, whitespace, delimiters, new throw statements and worker separation passed. Independent Python checks on Anchor and Triangles covered geometry, two fresh ID maps, all four node link keys, unknown plugin data and five invalid cases. These checks do not execute the C++ implementation. No CMake changes or compilation. When authorized, run bg2e::db::tests::runPrefabImportProbe with an existing scratch directory and doc/api/db/fixtures from an engine-side harness. Native factory behavior, nested dependencies, CPU lifetime and deferred rendering remain unverified. Next implement step 07.

### 2026-12-24 — Step 07 implemented

Added the engine overload in [prefab.hpp](../../lib/include/bg2e/db/prefab.hpp) and the shared load path in PrefabImport.cpp. [PrefabBinding.cpp](../../lib/src/bg2e/db/PrefabBinding.cpp) realizes the detached PrefabRoot in a supplied document cache or a new private cache. Node.cpp dispatches deferred loadResources on a pending root. PrefabImport.hpp and tests/db/prefabs/import.cpp now use shared CPU mesh storage for retry without copying the vertex arrays. DrawableCache.hpp, DrawableCache.cpp and DrawableCaptureState.hpp snapshot original material, transform and tracing definitions before applying owner edits and uploading once. DrawableComponent.hpp grants private adoption access. DrawableInstanceComponent.cpp refuses unpublished embedded references. See [load notes](../../doc/api/db/PortablePrefabFormat.md#loading-with-a-draw-engine).

Each used local ID receives a fresh in-memory registration. A job lease guards each identity during preparation. Temporary owners and instances retain the new uses until all placements and other components succeed. Pending instance appearance goes through bindResource with restoration enabled. Keep the root detached until adoption. The rollback guard unloads only the handles created by this batch, after temporary users and jobs release them. The existing full scene writer already groups by handle, exports ownerless originals, packages images and adjusts instance transforms for baked BG2 geometry. No scene writer change was needed.

git diff --check and static checks of headers, whitespace, delimiters, registration and cleanup order passed. Independent Python calculations on Triangles verified world positions, roughness, both UV channels and the scene export basis with and without the owner. No compilation, native execution or CMake changes. When authorized, run [runPrefabBindingProbe](../../tests/db/prefabs/binding.cpp) in an engine-side harness at a stopped boundary with an initialized engine, an existing scratch directory and doc/api/db/fixtures. It covers standalone and repeated document loads, deferred realization, cancellation and retry, failed binding with unrelated unused entries, independent edits, detach and reattach, owner removal and complete scene reload with the package moved away. These native checks remain pending.

Next implement step 08. The synchronous progress counters currently expand as resources are discovered. Preserve the private cancellation checks and batch lifetime across frames, release temporary bindings before jobs and registrations, and discard unpublished results if the destination document changes.

### 2026-12-24 — Step 08 implemented

Added [PrefabOperation](../../lib/src/bg2e/db/PrefabOperation.cpp) and the internal [editor bridge](../../lib/include/bg2e/db/detail/PrefabOperation.hpp). The public loadPrefab and savePrefab overloads drain the same phases synchronously. PrefabSteps, PrefabCapture, draw_resource_io, PrefabImport, Node, PrefabBinding and PrefabPackage separate live capture, texture readback, tree construction, resource binding and publication from detached worker work. The [format documentation](../../doc/api/db/PortablePrefabFormat.md) describes the fixed 10,000 ticks, thread ownership and cancellation points. Individual component calls, texture readbacks and drawable uploads remain synchronous within an owner batch.

[PrefabIo](../../apps/bg2e_composer/src/PrefabIo.cpp), SceneImporter, ImportRequest, AppDelegate and ImportActions use the existing single worker and exclusive loader. A main-thread validity check guards every resume and the final rename. A prepared import holds its registry lease and provisional registrations through command validation. Only an applied command accepts the import. Cancellation destroys suspended batches on the owner and schedules package cleanup on the worker. A committed save finishes cleanup even after cancellation. MainLoop shutdown drops its closures before the operation lease, so an undelivered session cancels, joins and releases its candidate there.

Extended the import and binding probes for ordered notifications, rejection before adoption, cache rollback and cancellation before publication. git diff --check passed. Static checks covered licenses, delimiters, whitespace and throw statements in 17 files, both direct drains, worker polling, cleanup order and publication guards. Independent Python calculations for Anchor and Triangles checked the empty and populated geometry ranges. These checks did not execute C++. No build, native tests, GUI run, timing tests or CMake changes.

Step 09 still owns the menu, pickers, overwrite confirmation, user-visible cancellation and warning presentation. Set the portable flag only for the new local import route. Start export at an idle owner boundary after confirming the resolved destination. Recheck editor selection, camera and player behavior and undo/redo with the existing ApplyImport path.

### 2026-12-24 — Step 09 implemented

Added scene-only File actions for Import Portable Prefab and Export Portable Prefab in [File.cpp](../../apps/bg2e_composer/src/actions/File.cpp). [PrefabIo.cpp](../../apps/bg2e_composer/src/PrefabIo.cpp) resolves a picked folder, queues a local portable request, and sends a single selected branch and the native save dialog path to DocumentIo. Selection and document generation are checked after settling edits. The exclusive loader displays an Escape cancellation hint and uses the existing cancellation path. Model and legacy scene file filters and SDK library actions remain separate.

The internal PrefabOperation and PrefabPackage expose the replacement directory after worker inspection and before capture. The native dialog covers an exact existing document only when it is the sole entry. A redirected path or additional entries require confirmation of the whole existing prefab folder. Invalid and unrelated destinations fail inspection. Refusal cancels and cleans the workspace. A cancelled native dialog never queues an operation.

PrefabImport collects warnings for unregistered components while keeping valid nodes. ImportActions displays them after acceptance and activates each local prefab token at the queue head. ApplyImport and EditNodes keep the ordinary import selection and dirty-state policy. StructureCommands preserves the effective player when the number of enabled players changes automatic selection. Undo restores the original automatic or explicit choice, and redo restores the post-insertion choice. The insertion leaves the configured camera and open scene path alone.

Extended tests/db/prefabs/import.cpp and package.cpp for warning collection, save spellings, confirmation scope and preserving a declined target. git diff --check passed. Static checks covered 14 files, action order and scope, unchanged legacy filters and SDK workspace, dialog cancellation, worker handoff, insertion and undo/redo control flow. Independent Python calculations matched all six path spellings for Anchor and Triangles. No native probes, compilation, GUI run or CMake changes. Step 10 should check actual native dialogs, Escape during work, camera/player preservation, repeated insertion, history and package relocation alongside the earlier open checks.

### 2026-12-24 — Step 10 implemented, native verification pending

Reconciled the [format reference](../../doc/api/db/PortablePrefabFormat.md) with the shipped API signatures, owner and worker responsibilities, typed arrays, known dependencies and opaque plugin limits. Updated the [Composer guide](../../doc/apps/draw_composer.md#portable-prefabs), application README, import lifecycle and tutorial. They distinguish portable packages, legacy scene imports and SDK catalog prefabs and cover automatic package replacement versus manual scene cleanup.

Added a repeatable [independent fixture check](../../tests/db/prefabs/fixtures.mjs) and [verification guide](../../tests/db/prefabs/README.md). Extended [binding.cpp](../../tests/db/prefabs/binding.cpp) to insert into a camera-bearing destination, save the scene, export and move a complete prefab, hide the source, resave without an extension and reopen after moving the first export away. The probe checks sampler edits, explicit texture removal over an indexed texture, sharing, progress and packaged image locations.

Executed Node.js v24.22.1 on Anchor and Triangles. All nine buffers matched explicit little-endian reads, including UV fallback, winding, reference tangent calculation, world positions and material/tracing values. A separate JavaScript check of the documented TypeScript example with annotations removed passed 36 combinations of buffer, offset and forced fallback, plus invalid byte lengths. The fallback was simulated on a little-endian host. Static inspection covered action routing, cache ownership, validation, package paths, probe headers, Markdown links and whitespace. git diff --check passed.

The independent checks do not execute the C++ codec, engine, GPU, dialogs or SDK. No compilation, CMake edits, timing checks or GUI execution took place. Keep the outstanding checks above open until native results are recorded.

### 2026-12-24 — Composer menu and library follow-up

Renamed the existing Scene action to **File > Export Prefab…** and enabled
it for one selected node. Both standalone and SDK **Add From Scene > As
Prefab** now publish portable packages using the staged exporter. Catalog
insertion, SDK spawning and resource review recognize these packages.
Legacy linked JSON insertion and the separate SDK scene conversion remain
available.

Extended the binding probe and manual checklist. The independent Node.js
fixtures, static routing checks and `git diff --check` passed. Native and
GUI checks remain pending. No CMake changes or compilation.

### 2026-12-24 — Partial prefab loading and Composer insertion

Portable and legacy scene JSON imports now isolate component failures.
Unknown node types retain their supported fields and descendants. The
portable importer reports local dependency, geometry, attachment and
binding failures as warnings. Catalog audits remain strict. Composer and
structural editing recognize a fully bound prefab root, and Composer skips
components without history support before creating the insertion command.

Added regression cases for unknown records, failing factories, invalid
links, damaged geometry, partial binding, SDK insertion and edit validation.
Static routing and cancellation checks, git diff --check and the independent
Node.js fixtures passed. Native probes and Composer undo/redo still need
verification. No compilation or CMake changes.
