# Step 02 — Domain component and reversible Simulation workspace

## Implementation

Add PhysicsDomainComponent, component registration, reflection, persistence and Composer creation/removal via existing component commands or additive adapters. A valid domain frame is translation and rotation, including its ancestors. Diagnose scale, shear and singular frames. Its solver coordinates are local; moving the domain transports the view of its contents without imparting velocity or changing local gravity. A nested domain owns a separate world.

Add a Simulation workspace alongside Scene, Volume and Library using a distinct slot, toolbar preferences and new scoped actions under apps/bg2e_composer/src/actions/. Keep existing commands and actions intact. Use a simulation session controller. At entry, finish or cancel active edit transactions according to existing workspace policy, then snapshot component state before simulation. Prefer running on a verified isolated scene copy and retaining the exact original for restoration. Audit clone behavior, identity, component references and shared mutable resources; reject entry cleanly if isolation cannot be guaranteed. Preserve selection, active camera, document generation, save identity, history cursor and redo branch. Route session frame updates to the preview only.

Stop and restore on workspace exit, document replacement, shutdown, startup failure and runtime error. Stop jobs before releasing the preview. Document I/O reads authored state throughout. Keep authored edits and Undo/Redo routed to their existing editing workspaces. Support enter/stop cycles with an empty domain now so later steps have a real validation surface.

## Programmer validation and handoff

In Composer create and remove a domain, undo and redo the edit, save and reopen. Establish a redo branch, enter Simulation, stop, and confirm selection, component values, dirty indicator and redo are preserved. Repeat with an unsaved document and switch away from Simulation. Extend the physics probe for domain serialization and session restoration, requesting registration permission for any additional Composer-linked target.

Report the actual changes, test names, CMake regeneration requirement and results still awaiting programmer confirmation. Update [progress.md](progress.md) using the [resume instructions](summary.md#how-to-resume).
