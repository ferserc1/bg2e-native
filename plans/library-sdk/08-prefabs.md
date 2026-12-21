# 08. Create and instantiate library prefabs

[Plan](summary.md) · [Next](09-composer-and-analysis.md)

A prefab is an ordinary ModelNode with a JSON `file`. Reuse the scene document representation and validate the content before admitting a JSON file. Keep the existing individual BG2 path.

## Two inputs, one conversion

| Input | Preparation |
| --- | --- |
| Current selection | Capture a detached representation of the selected root, its components and descendants. Accept organizational roots without a Drawable. Collect live owners, ownerless instances, current unsaved geometry and appearance at the existing safe update boundary. |
| External scene or prefab | Read the document and resolve private paths from its own directory. Preserve the subtree and serialized components. Use CPU inspection when existing files suffice. Resolve source catalog links before remapping them. |

1. Keep the source document, selection, cache publications and original files intact. Reject stale asynchronous work after document or catalog changes. Identify dependencies outside the selection, including an instance whose owner is elsewhere.
2. Run the step 07 plan. Convert every referenced model placement to DrawableInstance in the prefab. Preserve existing independent instance state. Map repeated owners and instances to a single registered original where they share geometry. Preserve model-local transforms, joints, component ordering, nested children and plugin settings. Maintain the correct transform basis when exporting live geometry.
3. Keep procedural text and unrelated components intact. A component that requires a mutable owner, such as a geometry builder, needs an explicit supported export policy. Report unsupported conversions before publication instead of dropping the recipe or silently baking it. Keep non-model dependencies such as private replacement images and fonts inside the library package with correct relative paths.
4. Save the prefab with `@library` model links. Use the same transaction for the JSON, local sidecars, generated entries and selected ModelNode. Avoid dependence on the original scene, private paths in another scene or a nested file syntax.
5. On insertion, reuse [StageScene import](../../apps/bg2e_composer/src/StageScene.cpp) and [node-record handling](../../lib/include/bg2e/db/detail/EditableScene.hpp). Create fresh node identities, preserve plugin fields and exclude source main camera/player selection. If components reference internal node IDs, use declared remapping rules or report unsupported references. Do not rewrite arbitrary strings.
6. Share instantiation semantics with SDK runtime callers. Expand the tree once. Later structural edits to the source prefab affect future insertions only. Existing instances keep their model links. Reject malformed or recursive document inputs without partial insertion.

## Worked case

An owner door, its second placement and three placements of a window produce five instances and two originals. A second prefab referencing the registered door adds no new door. Insert the prefab twice in two scenes and preserve separate node identities, materials and transforms in every placement.
