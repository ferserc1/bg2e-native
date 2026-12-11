# Step 06 — Geometry Builder output destinations

## Implementation

Extend GeometryBuilderComponent with Drawable, Collider and Drawable + Collider targets. Preserve Drawable as the legacy/default behavior and retain existing drawable-only callers. Split CPU surface preparation from output publication so Collider alone works without draw::Engine, drawable creation or GPU resources. Evaluate the recipe once per changed revision and build requested outputs from the confirmed surface. Keep collision representation (mesh/hull) separate from destination. Direct primitive colliders still require no builder. Avoid collision rebuilds on visual material-only edits.

Track builder ownership of outputs separately from unrelated components. Prepare all outputs before committing recipe, target and revisions; keep prior outputs on failure. Preserve drawable lease/instance removal protections, empty-output semantics and resource identities. Persist destination and portable baked collision input, with reopening independent of reevaluation or Jolt serialization. Extend cloning, cache references, package/load and undo retention to collider-only and dual output.

Expose the destination in Volume authoring. Integrate with its private draft history and existing Apply flow via additive command/memento support; a document commit restores recipe, destination and outputs together. Cancel preserves the original state.

## Programmer validation and handoff

Run physics probes for CPU-only, dual and atomic failed publication, legacy files and round trips. In Composer publish each destination, test one simple shared shape and two sibling builders with detailed appearance and simple collision. Use overlay and a falling object to check the actual collider. Undo/redo target changes, save/reopen, then attempt to remove a drawable used by instances and verify the whole change is rejected.

Report the actual changes, test names, CMake regeneration requirement and results still awaiting programmer confirmation. Update [progress.md](progress.md) using the [resume instructions](summary.md#how-to-resume).
