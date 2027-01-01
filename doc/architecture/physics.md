# CPU physics and Composer Simulation

[API](../api/physics/index.md) · [Scene bindings](../api/scene/index.md#physics-components) · [Walkthrough](../apps/composer/simulation.md)

## Backend boundary

[World.cpp](../../lib/src/bg2e/physics/World.cpp) owns the Jolt adapter. Runtime initializes shared backend services. Each world owns its solver, scratch storage, registrations and clock interval. Immutable shapes can be shared. The CPU path has no graphics device or scene dependency. Public poses use double positions and float rotations. [Build precision](build_and_distribution.md#cpu-physics-distribution) selects backend position storage. Scene matrices, geometry and velocities remain float. Use local origins to keep float conversions small.

A unit is a metre. Time is in seconds, mass in kilograms and angular velocity in radians per second. Collider Euler angles and inspector slope limits use degrees. Coordinates are right-handed. A character stands along local +Y.

## Frames and contacts

[SimulationDelegate](../../lib/src/bg2e/physics/SimulationDelegate.cpp) indexes enabled domains in tree order. Each has a separate world, gravity and contact set. Nested domains inherit placement and start a fresh ownership boundary. Translating or rotating a domain carries the entire simulation frame. No inertial forces arise from moving that frame. Keep the ancestry rigid.

A rigid body at any descendant level supplies its origin and orientation in the nearest domain frame through its accumulated transforms. Prefer translation and rotation on intermediate ancestors to avoid shear from scaling. [Collider resolution](../../lib/src/bg2e/scene/ColliderGeometry.cpp) folds inherited scale, child transforms, offset and rotation into each piece relative to that rigid frame. An unowned piece uses domain coordinates and becomes static unless consumed by a character. A body with several pieces has one center of mass and one contact material. Dynamic objects collide with static and moving bodies in their world. Static pairs need no solve. Coincident surfaces across domain boundaries never interact.

## Scheduling

1. Accumulate elapsed time per active domain using its configured fixed frequency (30, 60, 120 or 240 Hz, default 60 Hz). Limit catch-up to eight ticks per frame. A positive suspension distance pauses beyond the configured radius from the domain origin and resumes at or below 95% of it. Measure from the preview camera to the domain origin. Discard paused time and resume with at most one fresh tick. The occupied visitor pins its nearest domain.
2. On the caller, reconcile gravity, poses, shape revisions and kinematic targets before a solve. [SimulationBody](../../lib/src/bg2e/physics/SimulationBody.cpp) reuses unchanged pieces. It stages a replacement before retiring the old handle, preserving dynamic velocities and deriving fresh inertia. A failed preparation keeps the previous registration intact.
3. [SimulationJobs](../../lib/src/bg2e/physics/SimulationJobs.hpp) distributes independent worlds over up to four lanes including the caller. Each lane runs serial `World::step()` calls with private solver jobs. Never read or edit a solving world. The barrier waits for completion even on failure.
4. Publish solved origins back to preview nodes on the caller, converting the domain pose to the immediate parent frame and retaining body scale. Rendering sees the resulting preview. A new session rebuilds ownership after structural edits.

## Character and platform stepping

The active FPS component samples look and movement through the scene graph, rotates normalized planar intent by yaw and latches jump on a press. Kinematic targets establish velocity for one fixed step. Preview platform controls interpolate a two-metre displacement along domain X or Y over two seconds. An unrenewed target stops on the next step.

The virtual character refreshes contacts against prepared motion. Walkable support contributes point velocity. Takeoff carries that motion into flight once. The solver integrates gravity, handles steps and slopes and refreshes the support state for queries. A jump without support expires. Teleport clears intent and momentum and samples contacts again. The capsule belongs exclusively to this controller.

## Transfers

[DomainTransfer](../../lib/include/bg2e/physics/DomainTransfer.hpp) converts an origin with `inverse(destinationWorld) * sourceWorld * sourcePose`. Rotate both velocities by the relative rotation. Translation of a frame adds no velocity. Stage the destination registration and placement before releasing the source. Roll back failed placement. A runtime transfer places the body directly under the destination domain. Transfer independent descendant bodies in the same world separately before transferring their ancestor. A transferred dynamic body starts awake even if asleep at departure because previous support contacts belong to the old world.

A visitor keeps its feet in world space. Convert momentum separately from commanded walking, project heading onto the destination horizontal plane, stand along the new +Y and refresh support. Occupancy now pins the destination. An authored rigid body reparent uses a [separate command](command-memento/composer-scene-and-components.md#physics-edits).

## Selection and input

The [scene](../api/scene/Scene.md#camera-and-player-selection) owns the configured camera and player. A player searches its own node and enabled descendants for a usable camera. The scene resolves the fallback. The simulation delegate forwards input through the graph and calls component lifecycle hooks. Player and AI code submit the same movement commands to the character component. The active FPS requests capture at startup and on later activation. Applications can [suspend and restore capture](../api/physics/index.md#simulation-shortcuts-and-cursor-control) without stopping physics.

### UI interaction stations

[UIInteractionComponent](../api/scene/UIInteractionComponent.md) derives from [TriggerBaseComponent](../api/scene/TriggerBaseComponent.md) and uses a private box sensor. Its reflected `size` gives the full local extents. A conventional `TriggerComponent` can share the node and broadcast events independently. Place the box center at eye height. The collider overlay marks the screen on the local −Z face.

The first station entered by the active player saves the body and camera transforms. After physics publication, the simulation delegate advances the horizontal character position and upright heading, synchronizing each interpolated pose with the physical controller. The camera independently interpolates to the center and orientation of the box. A camera sharing the capsule node uses a view override so its pitch and eye height leave the capsule upright. Both transitions use smoothstep timing and quaternion interpolation. Keep the path clear because the scripted placement does not sweep the capsule against obstacles.

Holding the configured free look key captures relative motion and rotates the view. Releasing it restores the pointer and preserves the viewing direction. Escape takes priority over application shortcuts and begins the return from the current pose. The station restores the original transforms and cursor capture before releasing control. Remaining inside does not reactivate it. Leaving the volume, disabling the station, switching players or stopping simulation cancels the interaction immediately.

## Snapshot and restoration

[SimulationLifecycle](../../apps/bg2e_composer/src/SimulationLifecycle.cpp) settles interactions at a frame boundary. The [evaluated snapshot](../../apps/bg2e_composer/src/EvaluatedSceneSnapshot.cpp) copies enabled state and appearance and leases resident geometry. [SimulationSession](../../apps/bg2e_composer/src/SimulationSession.cpp) maps the configured camera and player onto the copied nodes. Drawable instances borrow geometry while keeping editable material state separate. The session restores the previous texture cache flags on exit or failed startup. The original stage remains the document. The preview keeps cameras and behavior components. The deferred renderer resolves `Scene::mainCamera()` each frame. During simulation the active player can provide its own camera. Otherwise the configured scene camera remains in use. Invalid frames, unsupported components, projection failures and snapshot warnings reject entry before playback.

Editor writers and [collider overlays](MainLoop_render_draw_gpu.md#collider-outlines) stay out of playback. Stop releases input, drains rendering, retires preview bindings and restores the original scene and camera. Simulation poses never enter save, export, undo or redo. See [workspace history](command-memento/composer-flow.md#workspace-history) and the [regression probe](../../tests/physics/world.cpp).
