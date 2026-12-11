# Step 03 — Body ownership, compounds and scene authoring

## Implementation

Introduce ColliderComponent and RigidBodyComponent with Kinematic/Dynamic modes. Require each rigid body to be a direct child of its domain. For each collider, walk from its node up to the nearest body owner or domain boundary. Register ownerless colliders as static in that domain. Gather body-owned pieces including the owner's own collider and deeper descendants; stop at nested domains. Keep runtime ownership indexed so fixed steps do not scan the tree. Handle add, removal, reparent, clone, loading and teardown. Report invalid placement through component diagnostics.

Expose boxes, spheres, capsules, cylinders, convex hulls and triangle meshes. Specify full primitive dimensions, capsule height including caps, local offset and orientation. Use CPU mesh data and immutable shared shapes. Apply effective scale once relative to the body/domain; account for scale on the body node while synchronizing only its pose. Validate native primitive scaling and degenerate geometry. Bake representable affine mesh deformation when needed. For the first version favor convex or convex compounds for moving bodies and triangular surfaces for static scenery; explain rejected unsupported combinations. Resolve collider material semantics explicitly, including differing materials on compound parts if supported, without promising per-piece friction from a body-only backend setting.

Build one body from many pieces. Maintain the node origin when backend center of mass differs. Rebuild changed pieces at safe boundaries; preserve requested mass or density and update inertia. Reposition static colliders when their transform relative to the domain changes, including inherited changes. During Simulation synchronize dynamic node poses after solving, kinematic targets before solving. Register inspector/creation, serialization, references and command retention. Preserve geometry and body identity across failed edits, undo and redo.

## Programmer validation and handoff

Build and run physics tests for ownership boundaries, scaled shapes, offset compounds, changed static ancestors and scene round trips. In Composer create a table with box colliders for its top and legs and a separate visual child. Drop it on a static floor, stop and check its authored pose. Reposition the floor parent and rerun. Undo/redo a dimension and a component removal; reload and repeat. Use visible geometry until step 04.

Report the actual changes, test names, CMake regeneration requirement and results still awaiting programmer confirmation. Update [progress.md](progress.md) using the [resume instructions](summary.md#how-to-resume).
