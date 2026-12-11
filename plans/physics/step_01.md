# Step 01 — Private CPU physics backend

## Implementation

Select and pin a compatible MIT-licensed Jolt release. Record provenance, license and private link/packaging implications for Linux, macOS and Windows. Request CMake permission for the dependency, engine link and physics probe registration before editing. Check installed headers, standalone consumers and packaged runtime dependencies. Keep JPH headers, definitions, handles and compile flags private. Follow the project GLM wrapper and platform ABI conventions.

Define Runtime, independent World objects, immutable shapes and world-scoped validated body handles. Use position/orientation poses, domain-space velocities, metres and seconds. Use a double-capable public position and keep the backend precision a build decision; document that scene transforms remain float. Support explicit mass or density, friction, restitution, damping, impulses, sleep and kinematic targets. Implement a fixed-duration world step with uniform local gravity, initially (0, -9.8, 0). Surface allocation, shape and capacity errors without half-created objects. Expose the backend-neutral shape construction and readback needed by step 03.

Start a registered headless CPU probe that later steps can extend without adding a target each time. Cover independent worlds, a falling body landing on a static floor, handles rejected by the wrong world, invalid dimensions, and kinematic motion. No renderer or window should be required by this API.

## Programmer validation and handoff

Build the library, physics probe and Composer with the approved regenerated configuration. Run the physics category; where available repeat the position check with a double-position backend. Open an existing document in Composer, select an object and switch workspaces. This checks startup and existing behavior only.

Report the actual changes, test names, CMake regeneration requirement and results still awaiting programmer confirmation. Update [progress.md](progress.md) using the [resume instructions](summary.md#how-to-resume).
