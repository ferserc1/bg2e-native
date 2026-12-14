# Physics integration plan

Build a CPU physics module backed privately by Jolt, with independently simulated scene subtrees and reversible authoring in Composer. Deliver rigid and character motion in domain-local metres, reusable collision geometry, editor overlays and a dedicated Simulation workspace. The final acceptance surface is apps/bg2e_composer. OpenXR, joints, vehicle dynamics, inertial reference frames and cross-domain contacts are outside this iteration.

## Implementation order

| Step | Deliverable |
| --- | --- |
| [01](step_01.md) | Private backend, world and shape contracts, physics test registration |
| [02](step_02.md) | Domain authoring and isolated Composer Simulation workspace |
| [03](step_03.md) | Static colliders, rigid bodies, compounds and scene persistence |
| [04](step_04.md) | Collider overlays and shared appearance preferences |
| [05](step_05.md) | Domain scheduling, migration and kinematic platforms |
| [06](step_06.md) | Geometry Builder output destinations |
| [07](step_07.md) | Character locomotion, first-person input and jumping |
| [08](step_08.md) | Integrated Composer acceptance and lifecycle regression checks |
| [09](step_09.md) | API, architecture and application documentation |
| [10](step_10.md) | Engine simulation lifecycle, scene references, player control and Composer preview |

## How to resume

1. Read the repository instructions, this summary and [progress.md](progress.md). Start with the first incomplete step. Inspect the files and any outstanding programmer feedback before editing. Record partial work rather than restarting it. Read the engine architecture reference before changing internals.
2. Keep changes scoped to that step. Obtain explicit permission **before editing CMake files**, including test registration or private dependency wiring. Identify the files, reason and expected regeneration. Record the scope of any approval. Seek authorization for additional public API changes outside the requested design.
3. For each new test, add it to the existing CMake/CTest suite under the **physics** label, using tests/physics/ for sources. tests/CTestSuite.cmake already provides bg2e_test_target and bg2e_register_test, whose label argument accepts physics. Preserve any additional device locking, fixtures or platform requirements. Never leave a new test outside the build.
4. The programmer runs configuration, compilation, tests and interactive checks. After **every** step, report what changed, actual tests added or affected, whether to regenerate CMake and why, build targets, exact test invocation and concrete Composer actions with expected results. Distinguish source checks from runs reported by the programmer. With BG2E_BUILD_TESTS enabled, the category command is `ctest --test-dir <build-dir> -C <config> -L '^physics$' --output-on-failure`; use the programmer's configured directory and configuration. Give an exact test-name filter for a narrower run when appropriate.
5. Update progress.md at each handoff with the current step, files and decisions, open issues, approval scope, programmer checks and outcomes, and the next action. Use planned, in progress, awaiting programmer validation, or validated. A pending build or manual check stays pending until the programmer reports the result. Resume failures at the owning step. The final documentation step incorporates the validated behavior.

## Composer editing and simulation contract

Use the [existing command/memento architecture](../../doc/architecture/command-memento/index.md). Add adapters or new commands for authored physics operations. Preserve current command behavior, identifiers, workspace masks, ordering and history semantics. Route continuous edits through preview, cancel and single-entry commit. Retain the prior authored state and resource ownership needed for undo/redo; rebuild backend handles from that state. Validate save identity, failed operations and replay as well as visible state.

Simulation is a **new workspace**. Capture pre-simulation component state before the first tick and restore it on exit. Simulated poses, platform motion, input and support contacts are session state. Simulation must preserve command history, redo branches and document dirty/save identity exactly. Keep runtime poses out of save, autosave and export paths. Reuse existing workspace and action registration conventions, including Window last and About last. Application preferences and preview navigation do not create scene commands.

## Verification baseline

Use a disposable Composer document with a domain, floor, falling object, platform and character as the steps become available. Verify each feature in the earliest step where it is visible. The first step has only a Composer startup regression check; its backend behavior is verified through the registered CPU probe. Keep simulation gizmos hidden, so visual acceptance uses drawables or the player camera during simulation and collider overlays in editing.
