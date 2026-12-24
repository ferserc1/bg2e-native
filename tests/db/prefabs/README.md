# Portable prefab verification

Use [the v1 contract](../../../doc/api/db/PortablePrefabFormat.md) and
[Composer workflow](../../../doc/apps/draw_composer.md#portable-prefabs).
Keep the reference packages read-only. Work in a new disposable directory
for every overwrite, relocation or broken-input case.

## Independent fixture check

From the repository root run `node tests/db/prefabs/fixtures.mjs`. No
dependencies or graphics context are needed. This checks both reference
documents, canonical Base64, the nine buffers, little-endian reads, UV1
fallback, the expected triangle tangent, world coordinates, material
inheritance and tracing flags. It checks the files independently of the
C++ reader and renderer.

## Native probes

These sources are outside the CMake targets. Use a C++20 harness built
against the matching engine. The probes using private DB and draw headers
need `lib/src` on the include path and access to the private implementation
symbols in the engine test build. Run the two programs with their own
entry points separately. Use the existing component registrations for
typed import. For graphics cases use an initialized draw engine at a
stopped resource-update boundary and release all test objects before
engine teardown.

In this table `scratch` is an existing disposable directory and `fixtures`
is the absolute path to [doc/api/db/fixtures](../../../doc/api/db/fixtures).
Functions in `bg2e::db::tests` must return true. Executables must exit zero.

| Source | Arguments or call | Checks |
| --- | --- | --- |
| [probe.cpp](probe.cpp) | `scratch fixtures` | Path resolution, destination conflicts, exact names, links where supported, envelope and representation preservation. Keeps its generated directory for inspection. |
| [geometry.cpp](geometry.cpp) | `fixtures/Triangles/Triangles.bg2prefab` | Indexed submeshes, winding, both UV sets, generated tangents, malformed buffers and cancellation. |
| [import.cpp](import.cpp) | `runPrefabImportProbe(scratch, fixtures)` | Camera-free CPU load, missing factories, warning collection, fresh IDs, remapping, duplicate owners, invalid references, path escapes and progress. |
| [capture.cpp](capture.cpp) | `runPrefabCaptureProbe(engine, scratch / "Absent", linked)` | Use a nonexistent destination and a realized SDK node for `linked`. Pass `nullptr` to skip only the SDK case. Checks equal independent owners, shared geometry, zero scale followed by 0.15, material patches and job cleanup. |
| [package.cpp](package.cpp) | `runPrefabPackageProbe(scratch, fixtures)` | Confirmation scope, colliding names, nested images, fonts and notices, cancelled replacement, changed target, rollback and unused-file cleanup. |
| [binding.cpp](binding.cpp) | `runPrefabBindingProbe(engine, scratch, fixtures)` | Eager and deferred binding, cancellation before adoption and commit, partial binding, structural validation, shared edits, owner removal, cache isolation, full scene save and reopen, package move and resave with sampler overrides and explicit texture clearing, portable catalog export and insertion in standalone and SDK sessions. |

The binding probe moves the source directory out of reach before opening
the exported package and saved scene. It also moves the first export out
of reach before loading the resaved copy. Run the editor restart check
below to exclude reuse of any process-local image or model cache.

## Composer and compatibility checks

Check that **File > Export Prefab…** is disabled with no selection or
multiple nodes and enabled with a single group, drawable or instance.
In both standalone and SDK Composer, use **Edit > Add From Scene > As Prefab**
in the library. Verify that the entry points to `name/name.bg2prefab` in
the catalog resources and survives reopening the catalog and cleaning
unused resources. Insert it twice and check that existing JSON entries
still load.

1. Open a disposable camera-bearing scene. Record the scene path, player,
   camera, selection and dirty state. Cancel each native dialog. Try export
   with zero, multiple and one selected node. Only the single selection
   should open a save dialog. Export alone must leave the recorded state
   and undo history intact.
2. Insert Anchor under a translated parent, then Triangles twice under the
   same parent. Verify local transforms against the reference values. Edit
   the first owner’s geometry. Only its linked instance should follow.
   Check the ownerless instance and the second insertion independently.
   Undo and redo each insertion as one edit. Check the original camera
   and player, including the case where a sole player was implicit and
   the inserted subtree adds a second player.
3. On a working copy, add an unregistered component. Check the warning and
   surviving descendants. Separately break an index, a drawable reference
   and a required image. Each import should retain the unrelated nodes,
   components and geometry. Check undo and redo. Repeat with a runtime-only
   plugin component and a legacy JSON prefab. Cancel an import and verify
   the old document and cache remain intact.
4. Export a subtree containing a linked SDK model, an ownerless instance,
   nested transforms, an image and a font. Save once with an extension
   and once without it. Check the resolved directory. Decline replacement,
   then accept after removing a resource from the subtree. Only the
   accepted save should remove obsolete files. A non-prefab directory
   with unrelated files must remain unchanged.
5. Copy the whole exported directory to a separate location. Close Composer
   and make the disposable source scene, original package, models and
   catalog unavailable. Start a fresh session with no catalog. Import the
   copy, save the scene completely and close Composer. Move the copy away
   and reopen the saved scene. Check all textures, UV orientation, fonts,
   per-instance materials, shared edits and tracing settings.
6. Press Escape during load and before publication. Replace the document
   with a queued import, then close during a worker operation. Check that
   stale results are discarded, existing files survive, temporary folders
   are released and subsequent operations work. A completed publication
   stays committed. Check progress order without timing thresholds.
7. Repeat the [legacy import](../../draw/composer_import/README.md),
   [scene IO](../../draw/composer_io/README.md), [manual scene cleanup](../scene_resources/README.md)
   and [draw resource](../../draw/drawable_resources/README.md) checks.
   Exercise the existing SDK [open](../../draw/composer_library/open_library.cpp),
   [replay](../../draw/composer_library/replay.cpp) and
   [catalog](../../draw/composer_library/sdk.cpp) probes with disposable
   projects. Confirm linked catalog placements keep their SDK semantics.
