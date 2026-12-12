# Physics implementation progress

Current state — [step 06](step_06.md) is validated. [Step 07](step_07.md) remains planned.

| Steps | Status | Programmer validation |
| --- | --- | --- |
| 01 | Awaiting programmer validation | Clean build and passing tests reported. Composer check not separately reported. |
| 02 | Validated | Correct behavior and passing tests reported. Warning fix awaiting rebuild. |
| 03 | Validated | Tests and available Composer checks passed, including a table assembled from box colliders. Precise visual checks carry over to step 04. |
| 04 | Validated | The programmer reported all tests and Composer checks passing. |
| 05 | Validated | The programmer reported all tests and Composer checks passing. |
| 06 | Validated | The programmer confirmed the tests and the Volume editing follow-up, including Center All and manual collider guidance. |
| 07–09 | Planned | Pending |

## 2026-12-12 — Step 01

The programmer explicitly requested step 01 and building vendored Jolt sources statically from project CMake. The build changes cover the private dependency and engine link in `lib/cmake/jolt.cmake` and `lib/CMakeLists.txt`, license installation and the step's CPU test registration in `tests/CTestSuite.cmake`. No later-step changes are included.

### Dependency and distribution

- Pinned [Jolt Physics v5.3.0](https://github.com/jrouwe/JoltPhysics/tree/v5.3.0). The [source tarball](https://codeload.github.com/jrouwe/JoltPhysics/tar.gz/refs/tags/v5.3.0) has SHA-256 `e7f9621e480646c434150e1fbe3a9410f4ec4b04ffe54791e0678326b741b918`. Reviewed the upstream [README](https://github.com/jrouwe/JoltPhysics/blob/v5.3.0/README.md) and [build guide](https://github.com/jrouwe/JoltPhysics/blob/v5.3.0/Build/README.md).
- `lib/third_party/jolt` contains the unchanged base file list in `Jolt/Jolt.cmake`, the Windows-only Natvis file required by that manifest and the MIT LICENSE (Copyright 2021 Jorrit Rouwe). 427 files including 125 translation units. ObjectStream optional sources, tools, demos, tests and upstream top-level build scripts are excluded. No network access during configuration or build.
- The upstream target builds with a locally scoped `BUILD_SHARED_LIBS=OFF`, PIC and hidden visibility. Only the private adapter object target consumes Jolt's includes, flags and macros. Linux and macOS link libJolt.a into the shared engine. Windows links Jolt.lib with the engine's MultiThreadedDLL runtime. No separate Jolt runtime, static archive or JPH headers are required by applications or the SDK. Distribution installs `licenses/jolt/LICENSE`. The shell and PowerShell variants of `scripts/create_standalone_project` and `scripts/update_libraries` copy this notice alongside the standalone project and already copy the public headers. Preserve the notice when redistributing the engine.

### Implementation

- `lib/include/bg2e/physics/all.hpp`, `lib/include/bg2e/all.hpp` and `lib/src/bg2e/physics/World.cpp` provide Runtime, shared immutable geometry and independent fixed-step worlds. A lazily initialized factory lasts for the module lifetime. Each world uses a single-threaded CPU job system, separate gravity, collision filters and validated body slots. No renderer or window initialization is needed.
- Public positions use doubles. The default backend uses float positions. `BG2E_PHYSICS_DOUBLE_PRECISION=ON` changes the backend and adapter together. Scene transforms and shape-local geometry remain float. Units are metres, kilograms and seconds. Density uses summed solid volume, including overlapping parts. Friction and restitution apply to the whole body. Triangle meshes and compounds containing them are static only. Kinematic targets last one tick.
- `tests/physics/world.cpp` is the CTest executable and test `physics_world` under label `physics`. It covers a falling sphere, isolated gravity and stepping, wrong-world and expired handles, capacity, invalid shapes, mesh restrictions, compound readback and origin, kinematic movement and stopping, sleep, impulses, mass, density and precision.

### Validation

Source checks passed for the exact upstream file set and byte contents, adapter includes, absence of JPH in the public physics header and probe, GPL headers, tracked diff whitespace and both shell scripts with `bash -n`. The repository has `architecture.md` in place of the referenced `skills.md`. PowerShell was unavailable. The agent did not run configuration, compilation, CTest, binary dependency inspection, standalone builds, packaging or Composer.

The programmer reported a discarded nodiscard Vec3 warning in World.cpp during compilation. Extracted the finite-coordinate check into requireFinite so mesh vertices can be validated without constructing a temporary vector. No CMake regeneration is needed for this correction. The programmer subsequently confirmed a warning-free build and passing tests, and requested step 02. No separate double-position, packaging or interactive results were reported.

Regenerate the existing Xcode build to discover the new sources, targets, option and test. Debug is the suggested configuration for this multi-config tree.

```sh
cmake -S . -B build-tests -G Xcode -DBG2E_BUILD_TESTS=ON -DBG2E_PHYSICS_DOUBLE_PRECISION=OFF
cmake --build build-tests --config Debug --target bg2e physics_world bg2e_composer
ctest --test-dir build-tests -C Debug -L '^physics$' --output-on-failure
ctest --test-dir build-tests -C Debug -R '^physics_world$' --output-on-failure
```

The last command is the narrow alternative. For the double-position check repeat configuration with `-DBG2E_PHYSICS_DOUBLE_PRECISION=ON`, rebuild and rerun the probe. Restore OFF and rebuild to return to the default. Building bg2e pulls in Jolt and bg2e_physics. Verify the packaged engine loads without a separate Jolt shared library and the notice is present when validating distribution.

In Composer open an existing scene, select an object and switch through Window → Workspace → Library and back to Scene. Expect normal startup, selection and editing with the document intact. No simulation UI is expected yet.

## 2026-12-12 — Step 02

The programmer explicitly authorized linking the existing physics probe with Composer. The only step 02 CMake edit adds COMPOSER to physics_world in tests/CTestSuite.cmake. The test name and physics label are unchanged. No additional target was introduced.

- Added scene/PhysicsDomainComponent.hpp and .cpp, scene/all.hpp exposure and resource scanning support in db/SceneResourceManager.cpp. The component stores local gravity and supports factory creation, reflection, cloning, full and reference-only serialization. Component diagnostics check every ancestor for non-rigid frames. Composer command/SceneRetention.cpp admits the component to the existing membership and reflected edit commands.
- Composer SimulationSession builds an evaluated scene snapshot at the settled workspace boundary. It retains the original stage root, clones the active camera and its projection, and binds separate fixed-step worlds to enabled domain copies in tree order. Controllers, selection, gizmos and procedural updates stay outside the preview. The existing snapshot copies instance appearance and leases resident geometry for reading. Unknown components, custom projections, invalid frames and snapshot warnings reject entry. Disabled subtrees do not simulate. Physics jobs run synchronously. A frame contributes at most 0.25 seconds while detailed scheduling awaits step 05.
- EditorUi, WorkspaceSlots and actions/ add Window → Workspace → Simulation and a separate toolbar with Stop Simulation and Escape. AppDelegate, SimulationLifecycle, TransformInteractions, ImportActions, EditorBaking, SceneCommands and CommandDispatch isolate input, history, editing and renderer attachment. The document remains bound to its original tree for IO. Stop restores the original render root before discarding the preview. Shutdown drains the renderer before preview cleanup.
- Extended tests/physics/world.cpp with domain registration, serialization, invalid ancestor transforms, isolated nested worlds, moving domain frames, active camera independence, failed entry, runtime validation and repeated saved/unsaved sessions with a real Composer redo branch. The CPU test exercises the session and dispatcher. Interactive acceptance still covers renderer attachment, UI selection and workspace transitions.

Regenerate the existing Xcode project for the new engine and Composer sources and the changed test linkage. The programmer runs the following checks. The final command also covers the existing workspace transition regression.

```sh
cmake -S . -B build-tests -G Xcode -DBG2E_BUILD_TESTS=ON
cmake --build build-tests --config Debug --target bg2e bg2e_composer physics_world app_workspace_transition
ctest --test-dir build-tests -C Debug -L '^physics$' --output-on-failure
ctest --test-dir build-tests -C Debug -R '^(physics_world|app_workspace_transition)$' --output-on-failure
```

In Composer, select an ordinary node and add Physics Domain through the component inspector. Edit gravity, remove the component, undo/redo, undo the removal, save and reopen. Check that the gravity survived. Undo a rename to leave a redo branch. Enter Simulation from Window → Workspace. Check the domain count, hidden gizmos and unavailable editing actions. Stop with Escape or the toolbar and verify selection, camera, values, dirty indicator and redo. Repeat in an unsaved document and switch directly to Library and back to Scene. Scale a domain ancestor and confirm the inspector diagnosis and rejected entry. Restore unit scale and retry. Bodies and collider UI start in step 03.

Source review and whitespace checks only. The agent did not configure, build, run tests or launch Composer. The programmer confirmed correct behavior and passing tests. Clang reported -Wpotentially-evaluated-expression in SimulationSession.cpp. Binding the component reference before typeid keeps the exact dynamic type comparison and avoids evaluating the smart pointer operator inside typeid. No CMake regeneration is needed. The programmer requested step 03. Confirmation of the warning fix remains pending.

## 2026-12-12 — Step 03

Implemented scene authoring and preview binding. No CMake files were changed for this step. The existing Composer-linked physics probe and its physics label are reused.

- Added scene/ColliderComponent.hpp and RigidBodyComponent.hpp, scene/all.hpp exposure and implementations in PhysicsComponents.cpp and ColliderGeometry.cpp. Both components use the existing factory, reflected property commands, detached cloning, serialization and reference-only paths. SceneResourceManager recognizes the components as having no files of their own. Composer command/SceneRetention.cpp and command/component/ComponentCommands.cpp admit physics membership, including on an existing Geometry Builder node without editing its outputs.
- A body is a direct child of a domain. A collider belongs to the nearest body up to the domain boundary. Unowned colliders are static. Disabled subtrees do not contribute. A body with no enabled pieces is diagnosed. The inspector reports invalid placement, missing geometry and incompatible primitive scaling. Shape construction checks mesh triangles and hull validity before publishing the preview.
- Boxes use full dimensions, spheres use a radius, and Y-aligned capsules and cylinders use total height. Offset and XYZ rotation in degrees are local. Round shapes require equal radial scales and spheres and capsules require uniform scale. Native primitives reject shear. Hulls and static triangle surfaces use indexed CPU drawable geometry on the same node, including each submesh transform. Affine deformation and mirrored winding are baked into private points and indices. Moving bodies require convex pieces. Static contact coefficients come from the collider. All pieces of a rigid body use its friction and restitution. Density uses summed solid volume, including overlaps.
- SimulationSession and SimulationBody build an ownership index on the isolated preview. Structural editing, including removal and reparenting, stays in the authored workspace. Each new session resolves the current tree. Fixed steps visit indexed bodies and their pieces, account for inherited transforms, update static and kinematic poses before solving and publish dynamic origins with retained scale afterwards. Replacement bodies are staged before retiring previous handles, preserving dynamic velocity and recalculating inertia. Failed preparation leaves the previous body intact. Unchanged piece shapes are reused. The session owns all handles and retires them before the worlds.
- Composer validation found that physics components blocked gizmo edits. The transform observer now accepts the exact Collider, Rigid Body and Physics Domain types for ordinary authored matrix edits. Retest translation, rotation, scaling and undo/redo on these nodes. Precise collider visualization remains pending step 04.
- Extended tests/physics/world.cpp (physics_world) with component registration, JSON scene round trips, cloning and reparenting, nested boundaries, invalid placements, scaled offset compounds, failed and successful rebuilds, mass from density, inherited floor translation and rotation, kinematic motion, dynamic contact, mesh deformation, degenerate geometry and primitive restrictions. Existing app_workspace_transition and draw_composer_schema coverage are useful regressions.

Regenerate because lib collects new source files at configuration time. Use the existing Xcode tree with tests enabled.

```sh
cmake -S . -B build-tests -G Xcode -DBG2E_BUILD_TESTS=ON
cmake --build build-tests --config Debug --target bg2e bg2e_composer physics_world app_workspace_transition draw_composer_schema
ctest --test-dir build-tests -C Debug -L '^physics$' --output-on-failure
ctest --test-dir build-tests -C Debug -R '^physics_world$' --output-on-failure
ctest --test-dir build-tests -C Debug -R '^(app_workspace_transition|draw_composer_schema)$' --output-on-failure
```

In Composer add a Physics Domain on an unscaled node. Add a floor box on a child of a movable parent with no rigid body. Add a table node directly below the domain with a dynamic Rigid Body. Put box colliders on the tabletop and leg children and use visible geometry. Enter Simulation and expect the table to fall and settle as one body. Stop and verify its original pose. Raise the floor parent, repeat and verify a higher resting position. Undo and redo a dimension edit and a component removal. Save, reopen and repeat. Try placing a body below a non-domain parent and check the inspector diagnostic. Collider outlines arrive in step 04.

The programmer reported passing tests and successful Composer checks with a table built from matching boxes and box colliders. Other shapes were hard to place without visible collision geometry. The programmer requested step 04.

## 2026-12-12 — Step 04

- GizmoAndSelectionRenderer and DrawOverlays.cpp collect enabled collider nodes independently of selection, gizmos and scene drawables. ColliderOutline.hpp emits box edges, three sphere circles, cylinder rings and profiles, and capsule rings, sides and hemispheres. Mesh and hull bounds use the indexed CPU vertices and local submesh transforms. The cache tracks mesh identity, geometry revision and submesh matrices. ColliderTransform.hpp shares offset and orientation with ColliderGeometry.cpp. The node world matrix supplies all inherited scale once.
- OverlayPass.hpp and OverlayPass.cpp add screen strokes after highlights and before transform handles. Clip segments before perspective division and expand them in final output pixels. The two draw/gizmo/stroke vertex shaders consume one instance per segment, reusing the gizmo fragment shader. Each acquired slot retains its own mapped storage. The pipeline is created on first use. These overlays never enter picking, scene assets or serialization.
- Composer AppDelegate opts in. SimulationLifecycle disables collider drawing for the preview and restores it on release. UISettingsWindow, SettingsWindows.cpp and EditorActions.cpp apply and persist colliderThickness and colliderColor separately from selection. Defaults are cyan RGBA (0, 1, 1, 1) and 1 pixel, clamped to 1–8.
- Extended the registered physics_world probe in tests/physics/world.cpp with colliderOutlines. It checks appearance independence, primitive extents, indexed local bounds, rotated edges, near clipping and pixel widths at different zoom levels and aspect ratios. No CMake files or test registration changed. Regenerate the Xcode tree to collect the new paired vertex shaders and private headers.

```sh
cmake -S . -B build-tests -G Xcode -DBG2E_BUILD_TESTS=ON
cmake --build build-tests --config Debug --target bg2e bg2e_composer physics_world manipulation_dual_mode geobuild_volume_preview ui_library_widgets ui_workspace_toolbar app_workspace_transition
ctest --test-dir build-tests -C Debug -L '^physics$' --output-on-failure
ctest --test-dir build-tests -C Debug -R '^physics_world$' --output-on-failure
ctest --test-dir build-tests -C Debug -R '^(manipulation_dual_mode|geobuild_volume_preview|ui_library_widgets|ui_workspace_toolbar|app_workspace_transition)$' --output-on-failure
```

Open the table in Composer. Check the separate leg and tabletop outlines, a collider-only child and a disabled branch. Select a narrow mesh rotated by 45 degrees in wireframe mode and check its oriented box. Try sphere, capsule and cylinder offsets. Change RGBA and thickness in UI Settings → Collider Outlines, compare 1 and 8 pixels at two zoom levels and render scales, restart and verify persistence independently of selection. Check Load defaults. Enter Simulation and confirm overlays disappear while the table still collides. Stop and verify outlines return. Check Metal and Vulkan where available.

The programmer reported all tests and Composer checks passing and requested step 05.

## 2026-12-12 — Step 05

- SimulationSession schedules independent 60 Hz domains with up to eight ticks per frame. SimulationJobs.hpp shares up to four CPU lanes including the caller. Workers only run World::step with world-private Jolt scratch and single-threaded jobs. Scene preparation and publication stay on the caller, with a completion barrier even on solver errors.
- PhysicsDomainComponent exposes and persists suspensionDistance in metres. Zero disables it. Pause beyond the threshold, resume at 95% or nearer and discard accumulated time. Reconcile gravity, geometry and targets before solving. SimulationSession::setPlayer pins the nearest domain of an occupied preview player, including after transfers. Player input and walkthrough integration belong to step 07.
- DomainTransfer.hpp converts solved origins and rotates linear and angular velocities without domain-induced motion. SimulationBody stages a destination body sharing the shape, rolls back failed placement and then retires the source. StructureCommands stores the authored transform and initial velocities in the existing reparent command, including implicit transform membership. Undo and redo restore placement and local state together.
- World.cpp retains solved kinematic velocity for queries and stops unrenewed targets before the next solve. SimulationBody drives a smooth two-metre local X motion over two seconds. EditorUi, AppDelegate and SimulationLifecycle queue preview-only controls at frame boundaries and discard them on exit. No document edit commands run in Simulation.
- Extended tests/physics/world.cpp in the existing physics_world target. domainScheduling covers six coincident domains, bounded catch-up, suspension hysteresis, pending edits, camera movement and occupied domains. domainTransfer checks oriented frames, both velocities, rejected cyclic placement, return transfer, authored replay and nested boundaries. movingPlatform checks contact, distance, velocity and stopping. The existing shape probe checks one-shot target velocity. No CMake changes, new targets or new compilation units. An incremental build of the configured Xcode tree is sufficient.

```sh
cmake --build build-tests --config Debug --target bg2e bg2e_composer physics_world app_workspace_transition draw_composer_schema scene_component_issues
ctest --test-dir build-tests -C Debug -L '^physics$' --output-on-failure
ctest --test-dir build-tests -C Debug -R '^physics_world$' --output-on-failure
ctest --test-dir build-tests -C Debug -R '^(app_workspace_transition|draw_composer_schema|scene_component_issues)$' --output-on-failure
```

In Composer use two separate unscaled domains, A and B. Use visible geometry and box colliders. Add a kinematic 4 × 0.5 × 3 m platform at A's origin and a dynamic 1 m box at local Y = 0.76 m, both direct children with friction 1. In Simulation enable Preview controls, select the platform and run its two-second motion. Expect the box to ride and stop. Move and yaw A. Stop and compare authored poses. For transfer, set both local gravities to zero, give a separate dynamic body a small initial X velocity and rotate B. Transfer to B in preview and check continuity. Move B to verify ownership. Stop, drag the authored body between domains and undo/redo once per placement. For suspension use a separate camera and a positive Suspend beyond distance just beyond the current distance. Move the camera back until Suspended, wait, then forward inside the inner threshold. Expect no catch-up burst. Check that Stop restores the original camera, parent, transforms and document history.

The programmer reported all tests and Composer checks passing and requested step 06.

## 2026-12-12 — Step 06

- GeometryBuilderComponent, GeometryBuilderPublication, GeometryBuilderSerialization and Node now track generated outputs separately. Existing callers and legacy files default to Drawable. The new overload accepts a confirmed surface, destination and collision representation. A collider can be built without a draw engine. Removing a live drawable still requires a graphics boundary and rejects active instances, unresolved references, jobs or frame uses. Empty results remove only generated outputs.
- ColliderComponent, PhysicsComponents and ColliderGeometry retain immutable local positions and triangle indices. Versioned hexadecimal words preserve binary32 coordinates and uint32 indices in scene JSON. Clones share these inputs. SimulationBody and DrawOverlays use them without a drawable. SceneResourceManager treats the recipe as inline data. Only static geometry supports triangle mesh collision. Moving bodies require a convex hull.
- VolumeTools, DraftHistory and VolumeSession expose Output and Collision, reuse confirmed geometry and keep draft changes private. VolumePublication and Dispatcher record Apply or a successful changed save as one document command. The command restores component membership, recipe, geometry, instance appearance and export paths. SceneRetention includes baked geometry in history accounting. ComponentCommands directs generated collider removal through Volume.
- Extended existing physics_world and geobuild_volume_publication probes. Coverage includes legacy input, CPU-only publication, simulation, cloning, unchanged collision on regrouping, rejected edits, dual save/reopen, failed saves, instance guards, document identity and undo/redo including a new node. No new target, source unit, CMake edit or additional approval was needed. Use the existing tests-enabled build without regeneration.

```sh
cmake --build build-tests --config Debug
ctest --test-dir build-tests -C Debug -L '^physics$' --output-on-failure
ctest --test-dir build-tests -C Debug -R '^(geobuild_(publication|volume_publication|scene_component|scene_serialization|volume_draft|interoperability)|draw_composer_schema|db_scene_resources|app_workspace_transition)$' --output-on-failure
```

For a narrow CPU run use `ctest --test-dir build-tests -C Debug -R '^physics_world$' --output-on-failure`. The full build includes bg2e, bg2e_composer and the probes above. CTest supplies the existing wall fixture for the GPU publication probe.

1. In Volume build a box, select Drawable + Collider and Triangle mesh (static), then Apply. Place it in a domain. Check the editing outline and drop a visible dynamic box onto it in Simulation.
2. Use sibling volumes under the same parent for detailed Drawable geometry and a simpler Collider. Check the outline and contact height against the simpler shape. For moving bodies use Convex hull.
3. Switch outputs, undo and redo in the draft and cancel. Check that the document stays unchanged. Apply a change and undo/redo in Scene. Save, reopen and check outputs and contacts again.
4. Create an instance of a generated drawable. Switching its source to Collider must reject the entire edit and leave the prior geometry and collision intact.

The programmer reported 9/10 tests passing. geobuild_volume_publication aborted at the dual reload assertion. Scene::deserialize wraps the saved root, so the last direct child was the saved root rather than the volume. The retained dual.json contained the generated drawable file reference, convex hull and 24 vertices with 12 triangles. The probe now finds the named builder recursively and compares the reopened vertices and indices. Source, saved artifact and whitespace checks passed. Rebuild geobuild_volume_publication and rerun `ctest --test-dir build-tests -C Debug -R '^geobuild_volume_publication$' --output-on-failure`. The programmer subsequently confirmed all tests passed.

### Volume editing follow-up

VolumeTools and VolumeSession now offer Center All alongside Duplicate and Remove. VolumePublication uses the current evaluated local bounds after boolean operations and translates every operand in one draft edit. The node transform remains unchanged. Empty previews cannot be centered. GeometryBuilderPublication now explains how to resolve a conflict with a manually added Collider without replacing it.

The programmer confirmed the follow-up works correctly. Step 06 is complete. Step 07 has not started.
