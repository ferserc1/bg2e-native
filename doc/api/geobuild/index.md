# Geometry builder API

`bg2e::geobuild` provides ordered solid recipes, boolean evaluation, logical surfaces, picking and dimension editing. The evaluation and editing APIs run on the CPU without a scene or graphics device. Include the header for the operation you need. Manifold is an implementation dependency and does not appear in these headers.

| Header under `<bg2e/geobuild/…>` | API and contract |
| --- | --- |
| `Recipe.hpp` | `Recipe`, `Operand`, `Primitive`, `PrimitiveTessellation`, `PrimitiveId`. The first operand is the seed. Later operations are applied in order. |
| `Evaluation.hpp` | `evaluate(recipe)` returns an immutable shared `EvaluatedGeometry` snapshot or an `EvaluationError` with a code, operand ID and diagnostic. An empty recipe or a boolean that clears the solid yields a successful empty snapshot. |
| `Regions.hpp` | `extractLogicalRegions(geometry)` groups edge-connected triangles from the same `TriangleSource`. Each `LogicalRegion` exposes triangle ordinals, local bounds and area. `triangleRegions` maps triangle ordinals back to region IDs. |
| `Groups.hpp` | `SurfaceGroups` owns an editable catalog and one optional group ID per region. `SavedSurfaceGroups` holds the versioned, geometry-based assignment references used for persistence. |
| `SurfaceVertices.hpp` | `bakeSurfaceVertices(revision, ownerToWorld)` produces owner-local positions, normals and tangents, two initially identical UV channels and indices in evaluation triangle order. UV projection uses the supplied world frame. |
| `DrawableAssembly.hpp` | `assembleDrawable(surface, groups)` produces CPU geometry for an ordinary `draw::Drawable` and a group-to-slot map. A successful empty surface yields a null drawable and an empty map. |
| `ViewportRay.hpp` | `buildViewportRay(input)` unprojects a logical viewport position into world and builder-local rays. Invalid inputs return `std::nullopt`. |
| `OperandPicking.hpp` | `OperandRevision` owns the triangulations shared by preview and picking. `pickOperands` returns ordered hits from the intact operands, including cutters. |
| `RegionPicking.hpp` | `pickRegion` returns the nearest logical region on the evaluated surface, with its revision, hit position and distance. |
| `PrimitiveDimensions.hpp` | `DimensionGesture::begin`, `drag` and `setExtent` compute new primitive matrices from a captured opposite-face anchor. |

## Recipes and evaluation

Cubes, cylinders and spheres have a centered one-unit canonical extent. Cylinders use Y for their axis. The affine `Primitive::localTransform` places the shape inside the builder, including rotation, scale, reflection and shear. The recipe validates finite, invertible affine transforms and primitive tessellation settings. Cylinder and sphere radial tessellation defaults to 32 segments, and the sphere defaults to 16 latitude segments. Evaluation can still fail, for example if tessellation exceeds the boolean library's capacity.

`add` and `duplicate` return newly issued nonzero IDs or `std::nullopt`. A duplicate is appended, with the source operation or Union when duplicating the seed. `replace` retains the operand ID and operation. `remove` and `move` maintain the seed invariant, and `setOperation` applies only to non-seed operands. `move(id, destination)` uses a final zero-based position. `lastIssuedId()` and `Recipe::restore(operands, lastIssuedId)` preserve order and the allocation counter across persistence. Rejected edits leave the recipe intact.

A snapshot carries outward-wound triangle triples and one `TriangleSource` per triangle. Provenance distinguishes the six cube faces, the cylinder caps and side, and the sphere exterior, including the source of an exposed subtraction face. Shared vertex indices describe adjacency before render-vertex duplication at UV seams.

## Surface assignment and drawable assembly

`RegionId` is a zero-based index valid only within one `LogicalRegions` snapshot. Region IDs follow first-triangle order. A single group can collect disconnected surfaces and faces with different orientations. Assigning a group replaces the previous membership for each supplied region. Assigning `std::nullopt` uses the implicit default material. Invalid group IDs, region IDs or a different revision cause the whole assignment to fail.

`createGroup` issues a stable group ID. `removeGroup` clears its assignments. The SDK can retain empty catalog entries. Assembly emits slots only for populated groups, with the default slot first when used, followed by populated explicit groups in catalog order. Read `DrawableAssembly::groupSlots` to find an emitted slot. Geometry is assembled from the existing baked vertices, so regrouping can reuse the same `SurfaceVertices` and preserve both UV channels.

Pass the recipe used for the evaluation to `SurfaceGroups::save`. On reload or reevaluation, call `SurfaceGroups::restore` with the new snapshot and its corresponding recipe. Stored references combine source patch, boundary and, when needed, triangle signatures. Unsupported signature versions and invalid catalogs throw. Unknown, conflicting or ambiguous references remain unassigned. Keep snapshots paired when assembling. A revision mismatch is an error.

## Viewport queries and dimensions

`ViewportRayInput` uses continuous coordinates measured from the top-left of the containing area. Convert integer pixel indices to their centers with an offset of 0.5, and supply the viewport origin and size in the same coordinate space as the cursor. Supply the displayed view and projection, the builder-to-world transform and the appropriate clip conventions. The defaults are forward zero-to-one depth and upward clip Y. Either ray uses the same parameter in world units from the near plane. Only the world direction is normalized.

`pickOperands` returns one nearest hit per intersected operand, ordered by distance with the lower primitive ID as a tie-breaker. Invalid input is `std::nullopt`; a valid miss is a result with an empty hit list. The caller owns repeated-click cycling. `pickRegion` returns `std::nullopt` for a miss or invalid input. Shared-edge ties prefer the lower region ID. Use `RegionHit::isCurrent` before applying a hit to a displayed snapshot. Both picking APIs accept an optional maximum distance to an external occluder, inclusive and measured in world units from the near plane.

`DimensionGesture::begin` captures the primitive, signed handle, world transform, snap settings and opposite anchor. The cylinder's Y handles refer to its caps. Its radial handles and sphere handles use the canonical bounding box. `drag` accepts signed outward world displacement from the original handle and clamps drag extent to at least `minimumDragExtent`. `setExtent` accepts an exact positive world size independently of snapping. Both return an optional local matrix; callers choose whether to display, commit or discard it.

The shared CPU intersection helper is `bg2e::math::TriangleRayQuery` in
`<bg2e/math/RayTriangle.hpp>`. Construct it with a finite ray origin and
finite nonzero direction. `intersect(a, b, c)` tests both windings and
returns a nonnegative ray parameter or `std::nullopt`. It uses the caller's
direction scale. Adjacent triangles use the same projected endpoints
when testing their shared edge.

See the [geometry builder architecture and examples](../../architecture/geometry_builder.md), [scene publication](../scene/GeometryBuilderComponent.md) and [linear snapping](../manipulation/reference.md#linear-snapping).

For drawable, collider or dual publication from one evaluated surface, see [GeometryBuilderComponent](../scene/GeometryBuilderComponent.md) and [Volume output](../../apps/composer/volume.md#output).
