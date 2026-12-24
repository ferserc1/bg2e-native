# 06 — Deserialize the subtree and retain CPU resources

Depends on [05](step_05.md). Trace [Scene](../../lib/src/bg2e/scene/Scene.cpp), [Node](../../lib/src/bg2e/scene/Node.cpp), [ComponentFactoryRegistry](../../lib/src/bg2e/scene/ComponentFactoryRegistry.cpp) and [EditableScene](../../lib/include/bg2e/db/detail/EditableScene.hpp).

## Work

- Provide the CPU variant of `loadPrefab` with scene-style progress and a detached subtree root. Separate worker-safe document parsing, geometry decoding and dependency checks from owning-thread component construction. Allow the same prepared data to feed the engine overload in step 07.
- Use an explicit per-import context for the package base, decoded resources, local IDs and pending placements. Ensure the returned CPU tree retains everything needed for later resource loading even after the input JSON and importer are destroyed. Avoid globals, thread-local state, fake model paths and public component signature changes.
- Reuse the scene node traversal and component factories through private helpers. Handle `drawableId` before the normal path-based model resolver. Preserve common component properties and deferred instance appearance. Do not weaken existing model-path validation.
- Avoid the strict registration preflight in `checkEditableNodes` for portable imports. Preserve structure and duplicate checks. Warn and skip unregistered components while keeping siblings, descendants and valid components on the same node. Do not invoke scene playback validation. Keep representation-only IO lossless for unknown records.
- Resolve relative dependencies from the package, including nested materials. Regenerate node identities per insertion and remap known internal node references consistently. Keep resource IDs separate. Return exactly the authored subtree without the synthetic scene wrapper. Preserve destination camera and player choices.
- On invalid required geometry, report a recoverable failure before touching the destination. Distinguish invalid resource data from an unregistered component.

## Completion evidence

Check transform-only and camera-free trees, unknown plugins beside valid components, known internal references, invalid IDs and two CPU loads of the same file. Verify that delayed realization has a defined owner for its CPU data. Update [progress](progress.md).
