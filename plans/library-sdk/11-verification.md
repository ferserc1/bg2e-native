# 11. Verify the complete implementation

[Plan](summary.md) · Final step

Run this phase after steps 04–10. Use authorized builds of the current sources and a disposable external SDK project. Respect platform generator requirements, build permissions and existing user content. Never use a personal Documents catalog as test data. Record platform, configuration, commands, results, diagnostics, skipped checks and reasons. A skipped device or unavailable OS remains unverified.

## Existing suites

Repeat the focused [step 03 cases](03-refactor-coverage.md), even if run earlier. Use [CTest registrations](../../tests/CTestSuite.cmake) to locate `db_scene_resources`, `draw_composer_document`, `draw_composer_schema`, `draw_db_representation`, `draw_db_load`, `draw_resource_io`, `draw_drawable_resources` and `draw_composer_clone`. Include the broader applicable CPU and GPU suites. Extend existing probes for SDK-specific expectations. Registration alone does not establish coverage.

Review and exercise relevant script fixtures for [project creation](../../scripts/sdk/TestProject.cmake), [maintenance](../../scripts/sdk/TestMaintenance.cmake), [payload](../../scripts/sdk/TestPayload.cmake), [release](../../scripts/sdk/TestRelease.cmake) and [macOS release](../../scripts/sdk/TestMacRelease.cmake). Use the actual prerequisites of each script. Rebuild consumers where required.

## End-to-end fixture

Prepare two scenes, two prefabs sharing one door, three window placements with distinct appearances, a local decoration, an applied material with a replacement image, a runtime-only plugin lookup and a model whose physical filename differs from its logical ID. Use originals with non-identity transforms, multiple submeshes and textures. Save, close both hosts, move the project or product and reopen from an unrelated working directory.

| Area | Evidence required |
| --- | --- |
| Standalone | Existing Documents location, default and alternate open/close, intact web packages including repeated dependencies, no generated SDK group or links. A complete scene remains usable without the source library. |
| Mode and paths | SDK stays explicit with missing scene config. Both development hosts see the same authored catalog. Missing or corrupt catalog reports its path without fallback. No open/close route remains in SDK Composer. |
| Lookup | Hidden nodes, case, IDs distinct from filenames, duplicates in sibling and separate branches, first complete match, manual warnings, unknown IDs, broken resources, wrong type and path containment. |
| Authoring | Import from a live subtree and external JSON. Preserve unsaved appearance, organizational roots, joints, plugin fields and fresh identities. No source mutation. Duplicate placements reuse one original. Independent edits and same-name different packages remain distinct. |
| Publication | Inject failure during dependency copy, destination collision and catalog publication. Compare pre/post files, catalog, handles and history. No partial prefab or orphaned staged package. |
| Persistence | Compare both scene JSON files and disk inventories. Shared paths remain logical, private paths stay relative, shared BG2 and inherited images are absent from scene exports. Verify Save As, reference-only save, mixed local/linked usage and unresolved recovery. |
| Appearance | Reload inherited and overridden slots, explicit null, zero and false, UV and sampler settings, local replacement texture and baked maps. Change one original default and confirm inheritance while explicit changes persist. Check transforms after repeated saves. |
| Runtime | Load without an owner node. Verify one cached identity within a document, independent materials, undo/redo, simulation, cancellation, closing one scene and opening the other. Exercise plugin-only material and prefab lookup. |
| Cleanup | Analyze nested dependencies and damaged links. Verify scene cleanup cannot remove catalog files. Delete a prefab or scene and confirm the remaining scene and runtime-only lookup still work. Reject stale cleanup plans. |
| Distribution | Create, Update and Add platform preserve authored content. Launch relocated macOS bundle, Linux folder, AppImage and Windows folder without the SDK checkout. Verify the complete library, private assets and external loading. No writes to packaged resources. |

Run available device checks with diagnostics enabled. Compare rendered placement and per-instance appearance before and after reload. Fix regressions and repeat affected checks. Record actual outcomes and residual platform gaps in [the summary](summary.md) before declaring completion.
