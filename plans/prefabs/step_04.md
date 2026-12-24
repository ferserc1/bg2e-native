# 04 — Capture a subtree in memory

Depends on [03](step_03.md). Review `Representations`, `PrefabCapture`, `snapshotResource` and the node writer in [draw_resource_io.cpp](../../lib/src/bg2e/db/draw_resource_io.cpp). Follow [DrawableInstanceComponent](../../lib/src/bg2e/scene/DrawableInstanceComponent.cpp) and [MaterialSerializer](../../lib/src/bg2e/utils/MaterialSerializer.cpp).

## Work

1. Inspect the selected subtree at a safe editor boundary. Collect owners and instances before emitting records so traversal order cannot affect ownership. Use cache scope and resource identity for sharing, never filename, name or content hash. Give uncached independent owners distinct local IDs. Resolve linked library geometry into the package.
2. Snapshot original geometry, transforms, tracing and `originalSubmeshes` independently from current owner edits. Capture a resource even when its only users are instances. Retain required cache resources until copied. Check revisions and release leases on every exit. Avoid copying or reading mutable engine objects on a worker.
3. Build index records with the codec and prepare component JSON overrides for the existing node serializer. Preserve ownership types. The SDK capture path currently converts placements to instances and stages BG2 files. Reuse its inspection logic without these behaviors.
4. Serialize owner materials completely. Reuse instance patch and overlay semantics against the original definition. Capture visibility, name, group, tracing, priority and transforms in the expected basis. Never bake or invert transforms. Preserve zero scale and subsequent edits.
5. Collect external dependencies for both original and effective materials, including inherited images, replacements and sampler changes. Keep paths pending until step 05. Respect serialization exclusions, text, primitive and geometry builder conventions. Serialize other components through the existing reference path. Omit document-level selections.

## Completion evidence

Check an instance visited before its owner, two equal independent owners, ownerless instances, linked source models and a non-geometric subtree. Confirm the snapshot preserves original versus edited materials, creates no BG2 files and leaves live paths, state and transforms untouched. Update [progress](progress.md).
