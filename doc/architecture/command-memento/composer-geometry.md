# Composer geometry

## Prepared geometry versions

`GeometryEdit` supports axis conversion, centering, floor placement, unit
conversion and prepared geometry replacement with ray tracing enabled or disabled.
Commands prepare immutable before/after CPU snapshots and the new native version
before history admission. Every document Drawable sharing the CPU Mesh receives
its own prepared raster buffers and, when supported and enabled, one BLAS per
submesh. The BLAS borrow exactly those prepared vertex/index buffers.

CPU geometry is deduplicated by Mesh identity and published once per shared mesh.
Materials, Drawable identities and submesh membership remain unchanged. Vertex
and index counts may change; the number of submeshes must remain fixed.

## Drawable menu

Composer registers the seven Scene workspace actions under **Drawable** for both
the menu and the customizable toolbar. Each invocation edits the whole drawable
of each eligible selected node and creates one undo entry for the batch.
Composer logs the name and reason for each skipped node. Drawable instances,
procedural text and the visual output of a geometry builder are read-only here.

**Apply Transform** bakes the node's local matrix into its geometry and resets
the node matrix to identity. **Apply Scale** bakes the lengths of its local
axes. The residual matrix preserves translation, axis directions, shear and
reflection. Both actions require an existing transform and skip singular
transforms. Submesh coordinate frames are preserved. When different frames
require different positions for a shared vertex, the modifier splits that vertex.

Composer plans the selected nodes in parent-first order. Each bake prepends
its matrix to the direct children's local transforms, creating a transform
component where needed. A selected child uses that compensated matrix for its
own edit. Undo restores the original meshes and matrices and removes any
transform components added by the action.

## Publication and replay

Known geometry producers stop before preparation and publication. Before each
exchange Composer drains outstanding GPU resource readers. All fallible copies,
uploads and BLAS builds finish before live CPU data or native bindings change.
The batch then swaps CPU payloads and exchanges raster buffers and dependent
BLAS together. Preparation failure leaves the live version unchanged. An
unexpected partial exchange is compensated; failed compensation faults history.

The command keeps the displaced complete native version. Undo and redo exchange
that version with the live one, using exact captured CPU payloads rather than
reapplying inverse arithmetic or rebuilding BLAS. Axis conversion maps
`(x,y,z)` to `(x,-z,y)`; normal and tangent magnitudes, zero vectors, winding and
UV sets are preserved by axis conversion. Redo does not recalculate
bounds from the current selection.

Replay checks document membership, Mesh/Drawable identity, live CPU/raster
agreement, BLAS buffer/range correspondence, and the expected CPU snapshot.
Changes to device, tracing eligibility, or unsupported external writes reject.
New document aliases require a new command rather than silently retaining stale
native geometry. SDK owners sharing mutable CPU geometry outside the Composer
document remain responsible for their own synchronization and rebuilds.

## Memory and retirement

The command owns both CPU snapshots and prepared geometry. Composer limits
the number of recorded commands independently of their size. Eviction and
redo-tail discard schedule a GPU drain before command destruction.
Each version retains raster buffers alongside its dependent BLAS. Renderer
acceleration keys distinguish native mesh and BLAS identities/generations, so a
geometry exchange selects a compatible TLAS generation on the next extraction.

This implementation favors retained complete versions and conservative device
waits over rebuilding on replay, in-place BLAS updates, compaction, or fine-grained
fence retirement. It uses more history memory to keep replay deterministic.

## Resource-backed instances and owner replacement

Mixed selections skip direct instance targets and edit eligible owners. UV2
generation remains owner-only. Resource-backed instances share
the owner's raster/BLAS versions, so they do not receive independent native builds
when shared geometry is exchanged. History retains each required resource version
through explicit History leases and charges independent appearance separately.

`ReplaceDrawable` prepares a new owner realization and independent before/after
instance states, reconciled by submesh index. Replay restores the same identity,
native versions, original definitions, instance materials and selection. Failure
before admission leaves the scene intact; failed compensation faults history as
in other geometry commands. See [resource architecture](../drawable_caches_and_instances.md).

## Volume publication

[Volume](../../apps/composer/volume.md#output) keeps destination, collision choice and operand edits in private draft history. Apply or a successful changed save records one Scene operation. Replay restores recipe, generated component membership, collision surface, visual resource versions, instance appearance and export paths together. A failed save rolls back the proposed publication and leaves the draft available. Remove a generated collider by changing the builder destination. Manual collider edits use ordinary [component commands](composer-scene-and-components.md#physics-edits).
