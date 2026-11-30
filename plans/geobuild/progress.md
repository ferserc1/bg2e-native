# Geometry builder progress

Read the [execution protocol](summary.md#execution-protocol) before acting. Current is the only implementation unit authorized by a request to continue.

| Field | Value |
|---|---|
| State | COMPLETE |
| Current | None. |
| Next after validation | None. |
| Successor preview | None. |
| Current summary | Added an industrial mode to the native interoperability probe and a matching TypeScript reader check. The fixture includes two independent coplanar builder walls, full-height and ordinary openings, jambs, cylinder and sphere patches, an OBJ/MTL reference, an independently shaded instance and an orbit camera. The package also contains a camera-only Composer scene and an isolated, textured BG2 wall. |
| Verification evidence | Passed on arm64 macOS 27.2.1 with Apple M4 Max Metal and Apple Clang 21.0.0, linked to the local bg2e C++ SDK (SDK header version 0.1.0, scene format 1.0.0). The native probe verified two disconnected fronts vs one connected window front, cycling, shared finish, curved UV ranges, unchanged UVs on move and realignment after regeneration. Split wall grew from 1 to 3 slots and was also tested at equal count and after truncation. Window wall shrank from 3 to 2 slots. Save/reload, C++ re-edit, independent instance materials, standalone local geometry, both UV channels and PNG dependencies passed. The installed bg2e-js 2.7.1 distribution and bg2io 1.0.7 WASM loaded the same scene and BG2 in Node 24.22.1 with a file and image API adapter. Unknown builder components were ignored, and the baked geometry, both UV sets, slot materials, checker dependency and independent instance matched. Headless browser checks did not complete, so browser rendering remains unverified. The legacy interoperability, workspace toolbar persistence, scoped shortcuts, grid, dimensions, region picking, viewport and Metal preview probes passed. The imported reference uses assets/simple_cube.obj and assets/simple_cube.mtl. Isolated export: /Users/fernando/desarrollo/bg2e-native/bin/geobuild-validation.orpvak/workflow/standalone/wall.bg2 with df772a615b495f07-0.png beside it. The user reported that the Composer workflow worked correctly and requested removal of the transient preview-update message. The message was removed in source and git diff --check passed. The user subsequently confirmed that everything worked correctly. |
| User validation | Open /Users/fernando/desarrollo/bg2e-native/bin/geobuild-validation.orpvak/workflow/industrial/industrial.json in Composer. In Split wall, click the full-height slit repeatedly to cycle wall and cutter, check 0.05 m relative snapping and undo, then check that both disconnected fronts share the same material preview. In Window wall, check the connected front and hover the curved patches. Apply an edit, Save As, reopen and compare the baked wall and instance. Customize Scene and Volume toolbars differently and verify both after restart, including scoped Delete and shared grid settings. Open /Users/fernando/desarrollo/bg2e-native/bin/geobuild-validation.orpvak/workflow/empty/empty.json and import /Users/fernando/desarrollo/bg2e-native/bin/geobuild-validation.orpvak/workflow/standalone/wall.bg2. Verify the local pivot, checker and finishes. The TypeScript consumer load is verified in Node. For the review correction, drag a handle or edit a dimension and check that preview updates do not insert a message or move the controls. |
| Blocker | None. |

## Validation log

Append one line per accepted substep with its identifier, user validation and any explicitly deferred checks.

- **1.1 accepted by the user.** git diff --check passed. A source-level Python check verified all 32 bit positions, 0x80000000 for slot 31, 0x80000001 for the union of slots 0 and 31, and 0xffffffff for all slots. Source review confirmed that activation rejects zero, combined and unregistered slots without changing state, and that reactivation succeeds without a state write. C++ compilation, runtime behavior and application compatibility remain unverified. No Composer run was reported.

- **1.2 accepted by the user.** Composer validation confirmed by the user. git diff --check passed. Source trace for Scene, Volume and a third registered slot: scene-only Open reaches all three surfaces only in Scene, shared Save reaches all three in every slot, a toolbar-only action can appear in layout and customization without a menu entry, and a Scene-or-Volume action reaches all three surfaces in those two slots only. Layout placement remains explicit and the picker lists eligible actions absent from the active layout. Source review also checked malformed or duplicate batch rejection before publication and the existing Composer registration path. Compilation was not run by the assistant.

- **1.3 accepted by the user.** Composer validation confirmed by the user. git diff --check passed. Source review traced platform modifier normalization, disjoint Delete handlers, shared Save, an action switching the active slot, disabled and text-input guards, legacy registrations and collection teardown. Added tests/app/workspace_shortcuts/main.cpp for key-up, overlap rejection and batch rollback, exactly-once dispatch, disabled actions, rebinding and teardown/recreation. The fixture was not compiled or executed. Focused text input was not exercised by the assistant.

- **1.4 accepted by the user.** Composer validation confirmed by the user. git diff --check passed. Source review traced explicit empty sides, hidden actions, separators, obsolete and duplicate ID cleanup against the projected catalog, bad-file fallback, and the legacy single-toolbar load path. Added tests/ui/workspace_toolbar/main.cpp for distinct preference files, path alias rejection, first-time write, legacy load and file preservation across activation. The fixture was not compiled or run. The two-workspace in-memory layout round trip remains unverified.

- **2.1 accepted by the user.** Composer validation confirmed by the user. git diff --check passed. Source comparisons verified action definitions, titles, settings filename, relative includes, and unchanged setup, resize, draw order and callback bodies apart from the new receiver and dimensions. Weak callbacks target the SceneWorkspace owned by EditorUi. Activation only selects the layout. Compilation was not run by the assistant.

- **2.2 accepted by the user.** Composer validation confirmed by the user. git diff --check passed. Source comparison verified 41 unique existing IDs with unchanged menu paths, exactly four shared actions, and nine unchanged shortcut definitions. Reviewed predicates, settings ownership, preferences paths and the hardwired Escape path. Compilation was not run by the assistant. Cross-workspace interaction remains unverified.

- **2.3 accepted by the user.** Composer validation confirmed by the user. git diff --check passed. Reviewed readiness, pending-work and same-slot paths, cancellation and the adjacent eviction calls. Added tests/app/workspace_transition/main.cpp covering clean and dirty documents with undo and redo, refusal during a reserved edit, state preservation and fresh history. The fixture was not compiled or run. Effective workspace switches remain unverified.

- **3.1 accepted by the user.** Composer validation confirmed by the user. git diff --check passed. An independent Python calculation checked 0.173 relative, 0.15 absolute, signed half steps and reversals. Added tests/manipulation/linear_snapping/main.cpp for these cases, continuous motion, alignment gating, invalid steps and gesture snapshots. The C++ fixture was not built or run, and preference persistence at runtime remains unverified.

- **3.2 accepted by the user.** Composer validation confirmed after the absolute alignment correction. git diff --check passed. An independent numeric check verified all three world axes and a tilted axis under rotated, nonuniformly scaled parents, including signed displacement, reversals and stationary samples. Source review checked the shared gesture calculation, matching world frames for draw, pick and drag and existing commit/cancel paths. Compilation and live checks were not run by the assistant.

- **4.1 accepted by the user.** Composer smoke check accepted. git diff --check passed. Inspected header dependencies and seed changes for add, duplicate, remove and both move directions. Added tests/geobuild/recipe/main.cpp covering order, ID stability, seed roles, scaled/reflected/sheared transforms and rejection of invalid transforms. The C++ fixture was not compiled or run by the assistant.

- **4.2 accepted by the user.** Composer validation confirmed. git diff --check passed. Verified the release commit, archive checksum, byte-for-byte source copies and parity with the 18 upstream core source entries. Reviewed private linkage and Distribution/standalone install rules. CMake configure/build, packaging and standalone consumer checks were not run by the assistant on Linux, macOS or Windows.

- **4.3 accepted by the user.** git diff --check passed. Independent Python checks verified closed, outward-wound and nondegenerate topology, default bounds and counts, minimum curved-primitive tessellations, and volume scaling and orientation with either determinant sign. Pinned Manifold source review traced reflection and face ID retention. The C++ fixture was not compiled or executed. Manifold runtime status and source ID round-trip remain unverified.

- **4.4 accepted by the user.** git diff --check passed. Independent Python calculations confirmed the expected volumes and connected component counts of the orthogonal fixtures. Source review traced status, shared indices, provenance and subtraction orientation. The C++ fixture was not compiled or run. Manifold runtime geometry, provenance and error behavior remain unverified.

- **5.1 accepted by the user.** git diff --check and whitespace checks passed. Independent Python checks verified the window hole, separate full-cut fronts, areas, and connectivity rules for shared edges, point contact and provenance. The C++ fixture was not compiled or run. Manifold-backed extraction and curved patches remained unverified by the assistant.

- **5.2 accepted by the user.** git diff --check and new-file checks passed. Independent Python checks confirmed canonicalization, signed zero, source-local coordinates, closed signatures and ambiguous matching. The C++ fixture was not compiled or run by the assistant.

- **5.3 accepted by the user.** git diff --check and new-file checks passed. Independent Python checks verified the slanted plane metric, opposing orientation, shared phase and curved-chart anchor behavior. The C++ fixture was not compiled or executed by the assistant.

- **5.4 accepted by the user.** git diff --check and new-file checks passed. Independent reference checks verified exact triangle coverage and populated slot order. The C++ fixture was not compiled or run by the assistant. Native realization and visual inspection remain unverified.

- **6.1 accepted by the user.** git diff --check, source assertions and new-file checks passed. Reviewed component registration, placement, clone and transform allowance. The C++ fixture was not compiled or run by the assistant.

- **6.2 accepted by the user.** git diff --check and source checks passed. Independent Python checks verified large decimal IDs and counters and exact double signatures. The C++ fixture was not compiled or run by the assistant.

- **6.3 accepted by the user.** git diff --check and source checks passed. The reported incomplete MaterialData build error was addressed with the defining ShaderData.hpp include. The offscreen publication fixture was not compiled or run by the assistant.

- **6.4 accepted by the user.** Native Metal save, failed Save As and retry, relocation, reload, standalone export and empty output passed. The existing TypeScript loader and real BG2 WASM consumed the same assets in Node. Composer-compatible validation scenes with orbital cameras were accepted.

- **7.1 accepted by the user.** The standalone viewport-ray probe compiled and passed for perspective, orthographic, reversed depth, infinite far, clip Y, subviewports, HiDPI, transformed owners and invalid inputs. git diff --check passed.

- **7.2 accepted by the user.** The standalone operand picking probe compiled and passed for enclosed and coincident operands, inside exits, tessellated misses, transformed distances and occlusion. git diff --check passed.

- **7.3 accepted by the user.** Region and operand picking probes passed, including wall fronts, subtraction jamb, sphere seam, edge ties, regrouping, obsolete revisions and occlusion. git diff --check passed.

- **7.4 accepted by the user.** The standalone primitive dimensions probe compiled and passed for anchored planes, reflection, shear, scaled parents, snapping, reversal and numeric dimensions. git diff --check passed.

- **8.1 accepted by the user.** Standalone draft history and workspace transition probes passed. Syntax checks passed. The reviewed inspector action is displayed inside the reflected Geometry Builder component.

- **8.2 accepted by the user.** Draft history, syntax checks and the offscreen Metal preview probe passed. Composer operand controls and preview were accepted.

- **8.3 accepted by the user.** Standalone volume viewport, region picking and operand picking probes passed. Syntax and whitespace checks passed.

- **8.4 accepted by the user.** The standalone manipulation and Metal preview probes passed after the cube correction. The preview submitted all six faces per handle. Full Composer build and interactive history were not verified by the assistant.

- **8.5 accepted by the user.** Composer validation accepted after simplifying surface material assignment, increasing outline contrast and removing empty slots on reassignment. The native split-wall probe verified reassignment, empty slot cleanup, undo and redo.

- **8.6 accepted by the user.** Composer Cancel behavior was confirmed after separating the discard action from Apply and Save. Native Metal publication, rollback, Save As, scene reload, material-only UV retention and saved-baseline verification passed. The assistant did not execute the live native Save As dialog.

- **8.7 accepted by the user.** Composer workflow and the revised Volume panel were accepted. The C++ and TypeScript consumer checks passed on the industrial fixture. Browser rendering remains unverified.
