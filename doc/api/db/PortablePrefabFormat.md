# Portable prefab format 1.0.0

A portable prefab stores one editable subtree in a UTF-8 JSON file at
`Name/Name.bg2prefab`. The directory is the unit to copy or move. The engine
manages its contents and replaces the whole directory on a complete save.
Keep unrelated files outside it. Never manually edit the contents of a
scene or prefab directory. See the [Composer workflow](../../apps/draw_composer.md#portable-prefabs)
for selection, replacement and cancellation.

Start with the [triangle package](fixtures/Triangles/Triangles.bg2prefab) or
the [transform-only package](fixtures/Anchor/Anchor.bg2prefab). Existing
[scene JSON](DrawableSceneFormat.md) and [SDK library prefabs](Library.md#sdk-prefabs)
keep their own path and resource rules.

## Document and paths

Keys and string identifiers are case-sensitive. Use unique object keys.
All fields described below are required unless a default or omission rule
is given. Validate JSON types without coercion.

| Root key | Value |
| --- | --- |
| `fileType` | Exact string `"bg2e::prefab"` |
| `version` | Object with integer fields `{"major":1,"minor":0,"rev":0}` |
| `drawables` | Object keyed by nonempty, document-local strings. Use `{}` when there is no model geometry. |
| `scene` | Array containing exactly one node object |

File references in the document use nonempty package-relative strings with
`/` separators, including material paths in the index and in overrides.
For example, `textures/clay.png` resolves beside the document under
`textures/`. Include every required file in the directory, including
inherited images, fonts and other component dependencies. Reject absolute
paths, escapes outside the package through traversal or links, catalog
references such as `@library/`, and external model dependencies.

## C++ representation IO

Include `<bg2e/db/prefab.hpp>` or `<bg2e/db/all.hpp>`. All five functions
take a caller-owned `std::string& error`. Check the return value before
using a result. A failed operation supplies a diagnostic.

- `resolvePrefabLoadPath(selection, error)` returns the absolute document
  path for an existing directory or matching regular file. It checks spelling
  and rejects symbolic links at the package and document boundaries.
- `resolvePrefabSavePath(selection, error)` resolves `P/Chair`,
  `P/Chair.bg2prefab` and `P/Chair/Chair.bg2prefab` to the same file.
  A resolution failure returns an empty path.
- `inspectPrefabSaveTarget(selection, error)` returns the resolved file
  in `path`, a `pathChanged` flag and a `destination` classification.
  Only `NewDirectory`, `EmptyDirectory` and `ExistingPrefab` are eligible.
  Inspection reads the envelope of an existing document without creating
  anything. Confirm replacement against the final directory when saving
  a complete package.
- `readPrefabDocument(selection, error, progress)` returns a JSON tree or
  a null pointer. It checks UTF-8, unique keys, the discriminator, version,
  index type and single root. Component registration and geometry decoding
  are outside this operation.
- `writePrefabDocument(document, selection, error, progress)` returns a
  boolean. It can create the package directory and publishes only the JSON
  file. It leaves existing sidecars in place and never packages resources.

Optional progress callbacks use `scene::SceneProgressCallback` on the calling
thread with three phases per document operation. Unknown components stay
in the tree. The representation uses the engine's `JsonNode` number precision
(float32). Use strings for opaque identifiers requiring exact large integers.
The legacy JSON scene and SDK library paths keep their existing contracts.

## Progress and cancellation

For `loadPrefab` and `savePrefab`, the callback receives a phase or item
label, processed ticks and a fixed total of 10,000. Ticks never decrease.
Empty phases can advance directly to the next range. The units describe
work stages and do not estimate elapsed time.

| Operation | Tick range | Work |
| --- | --- | --- |
| Load | 0–4,999 | Read JSON, check dependencies, decode buffers and generate tangents |
| Load | 5,000–6,999 | Remap identifiers and construct nodes |
| Load | 7,000–9,999 | Bind drawables, placements, fonts and other components when requested, then await adoption |
| Save | 0–2,999 | Inspect the destination, collect nodes, copy mesh blocks and serialize components |
| Save | 3,000–3,999 | Read generated textures |
| Save | 4,000–7,999 | Encode geometry by submesh and buffer |
| Save | 8,000–9,999 | Encode images, copy files, write JSON, validate and publish |

Direct calls drain the operation on the calling thread without a main loop.
The final tick means the loader accepted a returnable root or the writer
published the package. A callback that throws is disconnected.

Composer uses the internal `db::detail::PrefabOperation` bridge. Each
advance runs on the indicated thread. Notifications run inline there,
including on the worker, and only update a thread-safe loader. The callback
must remain valid through the last advance or acceptance. The owner polls
worker completion between frames and joins before accessing results.
Only cancellation can run concurrently. Keep the source tree, engine and
plugin registry alive and scene edits paused throughout the operation.

An editor import reaches 10,000 only after the insertion command succeeds.
Cancellation before adoption releases provisional cache entries. Cancellation
before publication discards the staging directory and preserves the previous
package. Once publication succeeds, cleanup finishes as a committed save.
A single codec checkpoint, GPU operation or component callback can run to
completion before cancellation takes effect.

## Loading a CPU subtree

Call `loadPrefab(selection, progress)` on the component-owning thread.
The optional scene callback runs synchronously during preparation and
node restoration. The result is a detached `std::shared_ptr<scene::Node>`
whose root is the authored node. A failure logs a diagnostic and returns
a null pointer. No camera, scene wrapper, active library or graphics
engine is required.

Keep the root alive until resource binding. It retains the decoded CPU
meshes, original appearance, owner edits and placement associations.
Instances retain their pending overrides. No temporary model files are
created. Image paths are checked during preparation. Keep the package
available for later texture and font loading.

## Loading with a draw engine

Call `loadPrefab(selection, engine, progress, cache)` on the owning thread
with submissions stopped. The callback and cache are optional. Pass the
destination document's shared drawable cache for insertion. Omitting it
creates a private cache on the supplied engine. An inactive cache or one
from another engine fails the import. The result is a detached, realized
root or a null pointer with a diagnostic.

For delayed loading, keep the CPU root detached, optionally call
`root->setDrawableCacheContext(cache)`, then call
`root->loadResources(engine)` before insertion. The existing void method
logs failure. A failed binding keeps the CPU records available for retry.
Use the engine overload when the caller needs a single success result.

Every insertion creates fresh cache entries without source aliases.
The cache snapshots each resource's original appearance before uploading
the owner's edited version. Instance patches apply once over independent
copies of those originals. Retain the same subtree across undo and redo
to preserve these identities. The cache keeps unused entries resident
until explicit unloading.

Use a complete `saveScene` to publish a scene containing imported models.
It exports each shared identity once, including instance-only resources,
and packages images beside the scene. Reference-only serialization cannot
supply an unpublished model path. Keep the original package available
for the live editing session until the exported scene is reopened.

## Saving a complete package

Call `savePrefab(root, engine, selection, progress, report)` with a
`scene::Node*` and updates stopped on the owning thread. The shorter
overload accepts an optional callback and logs diagnostics. Both return
`bool`. Inspect the destination and confirm replacement in the caller.

Keep the selected root, its descendants, the engine and referenced
resources alive and stable until the call returns. Check `report.error`
on failure and inspect `report.warnings` even after success. A successful
package save leaves the source graph and its file references unchanged.

Only the detached snapshot receives new relative paths. Existing nested
resources keep their locations. Other files use their basename with a
numeric suffix on collision. The packager follows material texture slots, environment images, text
fonts and their notices. EnvironmentCapture output directories must be
empty or package-relative. The packager cannot discover paths hidden
inside arbitrary plugin fields. A plugin using no files may register its
component as fileless. Components that may use files require explicit
packager support. Otherwise export fails. Representation-only IO retains
opaque fields without checking or copying those assets.

The writer prepares a complete sibling workspace and rechecks the target
before moving the old directory aside. It restores the original directory
on publication failure. If restoration fails, keep the workspace and use
the backup path in `SceneSaveReport::error`. Cleanup issues appear in
`warnings`. Replacement discards unused files. Do not edit the directory
during a save. Concurrent writers and crash recovery are outside this
contract.

## Tree and identity

Write nodes with `type` equal to `"Node"`, a unique nonempty string `id`,
a string `name`, booleans `enabled` and `steady`, and arrays `components`
and `children` of component and node objects respectively. Empty arrays are
valid. Component dispatch uses the string `type`. Preserve the existing
[scene component conventions](DrawableSceneFormat.md#scene-tree-and-component-dispatch),
including Transform, joints and procedural components with their own
serialization. Do not duplicate their generated outputs as ordinary models.

No camera or player is required. Omit document selections `mainCamera` and
`mainPlayer`. On insertion allocate fresh node IDs and remap known references
within the subtree. Leave destination selections unchanged.

For registered components the importer translates the top-level string
fields `nodeId`, `sourceNodeId`, `targetNodeId` and the string array
`nodeIds` before deserialization. Null means no reference. Non-null
references must identify nodes in this package, including forward links.
Other strings, drawable IDs and font identifiers are independent.
Unknown component types are skipped before interpreting these fields.

Each insertion also creates a fresh resource map. A drawable ID belongs to
a separate namespace from node IDs. Collect all placements before resolving
ownership. Each indexed resource has zero or one `Drawable` owner and any
number of `DrawableInstance` users. An instance may appear before the owner
or be the only user. Give independent owners different IDs even when their
bytes match. Never share resources across insertions based on local IDs.

## Original resources

Each value in `drawables` is an object containing the following fields.

| Key | Type and meaning |
| --- | --- |
| `name` | String display name, independent of the key |
| `transform` | Matrix D₀, the original drawable transform |
| `rayTracingEnabled` | Boolean authored resource default, true if omitted |
| `submeshes` | Nonempty ordered array of original submesh objects |

Each original submesh has string `name` and `groupName`, boolean `visible`,
a local matrix `transform` S₀, a full `material` object and a `buffers`
object. Preserve the original definitions independently of owner edits.
Use the authored resource tracing flag before placement overrides, even
when tracing is unavailable on the current device.

### Buffers

Each value is a standard Base64 string with padding when needed, without a
URI prefix or whitespace. Decode directly to tightly packed little-endian
scalars. There is no header, stride field, alignment gap or interleaving.

| Key | Element | Count |
| --- | --- | --- |
| `vertex` | 3 IEEE 754 float32 values, XYZ | N positions, N > 0 |
| `normal` | 3 float32 values, XYZ | N |
| `texCoord0` | 2 float32 values, UV | N |
| `texCoord1` | 2 float32 values, UV | Optional, N when present. Copy UV0 if absent. |
| `index` | uint32 | Positive multiple of three |

These are the only buffer keys. Derive N from the decoded vertex byte
length divided by 12. Require exact byte counts, finite values and local
indices in [0, N). Each consecutive index triple forms a triangle. Preserve
index reuse and winding. Use engine UV orientation without flipping V.
Generate tangents after decoding. Store positions in mesh space.

### Reading the buffers in TypeScript

Decode each Base64 value once to a `Uint8Array`. On little-endian hosts
an aligned byte view can back a `Float32Array` or `Uint32Array` directly.
Pass its byte offset and element count, as a Node.js buffer can occupy
part of a larger allocation. A typed array uses native byte order.
For other hosts or unaligned input, read individual words with an explicit
little-endian `DataView` and copy them into the destination array.

```ts
const littleEndian = new Uint8Array(new Uint32Array([1]).buffer)[0] === 1;

function prefabWords(bytes: Uint8Array, index: boolean) {
    const {buffer, byteOffset, byteLength} = bytes;
    if (!byteLength || byteLength % 4) return undefined;
    const count = byteLength / 4;
    if (littleEndian && byteOffset % 4 === 0) {
        return index ? new Uint32Array(buffer, byteOffset, count)
                     : new Float32Array(buffer, byteOffset, count);
    }
    const view = new DataView(buffer, byteOffset, byteLength);
    const out = index ? new Uint32Array(count) : new Float32Array(count);
    for (let i = 0; i < count; ++i) {
        out[i] = index ? view.getUint32(4 * i, true) : view.getFloat32(4 * i, true);
    }
    return out;
}
```

Pass `true` only for `index`. In Node.js, `Buffer.from(text, "base64")`
provides the byte view. Validate canonical Base64 first because decoders
may accept malformed input. Reject an undefined result and check the
counts, bounds and finite values above before constructing geometry.
For an omitted UV1, use `uv0.slice()` if the channels will be editable.
The [fixture check](../../../tests/db/prefabs/fixtures.mjs) compares
direct views against explicit little-endian reads.

## Placements

| Key | Value |
| --- | --- |
| `type` | `"Drawable"` or `"DrawableInstance"` |
| `drawableId` | Nonempty string resolving to a key in `drawables`. A `path` field is forbidden. |
| `priority` | Integer from 0 to 4294967295, default 0 |
| `rayTracingEnabled` | Authored boolean, defaults to the resource flag. Writers emit the explicit choice. |
| `resourceName` | Owner display string, defaults to the indexed name. Owner only. |
| `transform` | Current drawable matrix D. Owner only. Writers emit it, readers default to D₀. |
| `submeshes` | Ordered array with exactly one object per indexed submesh, matched by position |

An owner writes every current submesh field except `buffers`, including a
full material and current local matrix S. A complete instance record uses
the same appearance fields. An instance may instead omit any fields in
each record. Start with a private copy of the indexed defaults and overlay
the supplied values once. An empty object inherits the entire submesh.
Never inherit edits from another placement.

### Matrix conventions

A matrix is a flat array of 16 finite numbers in column-major order
(`4 * column + row`). Translation occupies offsets 12 through 14. Use
column vectors. W is the product of ancestor and node Transform components
using `transformMatrix`. A missing Transform contributes identity.

| Placement | Position in world space |
| --- | --- |
| Owner | `W * D * S * p` |
| Instance inheriting the submesh transform | `W * D₀ * S₀ * p` |
| Instance with explicit submesh transform T | `W * T * p` |

T replaces the entire inherited product. Store the owner's local S separately
from D. Do not bake, invert or reapply these matrices. Use affine drawable
and submesh matrices with last row `[0,0,0,1]`. Preserve the existing
[instance transform validation](DrawableSceneFormat.md#drawable-instance)
for explicit T. An invalid override retains the inherited value with a
diagnostic. A node Transform may temporarily have zero scale. Keep editing
and rendering recoverable when the next valid value arrives.

### Materials

Full records use the [scene PBR material fields](DrawableSceneFormat.md#material-object)
and [six texture slots and controls](DrawableSceneFormat.md#texture-slots-and-uv-controls)
with their exact JSON types, enum ranges and historical `ambientOcclussion`
spelling. Emit all scalar, color, flag, name, group, UV, channel and inversion
fields supported by that schema, even for inactive slots. Emit each source
as a package path with its complete settings object or as explicit `null`
for an unassigned slot. Keep material visibility separate from submesh visibility.

Instance material patches may omit any field. Omission inherits, `null`
clears a texture, and a replacement path selects a new image. Apply partial
sampler settings to a copy of the inherited texture or to the new image's
scene defaults. A cleared slot ignores sampler settings and retains authored
UV controls. Preserve the scene rules for baked lighting and color space.

## Diagnostics

Reject unreadable documents, unsupported versions and invalid package
envelopes. Honor cancellation and keep the destination unchanged on failure.
Validate sizes, allocation arithmetic and package paths before use.

During import, restore unfamiliar node types as ordinary nodes and traverse
their children. Skip malformed child entries. For duplicate IDs the first
node owns the reference and later nodes receive fresh identities. A missing
factory, incompatible component, unresolved link or failed resource load
produces a warning. Continue with the remaining components and descendants.
Discard invalid indexed geometry and only the placements that require it.
Keep inherited values for invalid optional instance overrides. Catalog
audits still report damaged dependencies and unsafe paths.

Representation-only document IO preserves unknown records.

## Reference results

Both indexed resources in [Triangles](fixtures/Triangles/Triangles.bg2prefab)
contain one triangle with vertices (0,0,0), (1,0,0), (0,1,0), normals along
+Z and indices 0,1,2. UV0 follows XY. The first resource inherits UV0 for
UV1. The second explicitly stores UV1 at half scale. With an identity parent
the first vertex and material values must be as follows.

| Node | Resource | World position | Roughness | Authored tracing |
| --- | --- | --- | --- | --- |
| Owner | mesh-1 | (2,2,0) | 0.4 | true |
| Linked | mesh-1 | (5,1,0) | 0.2 | true |
| Ownerless | mesh-2 | (8,1,0) | 0.9 | false |

[Anchor](fixtures/Anchor/Anchor.bg2prefab) contributes a translation of
(3,0,0) without allocating any geometry. Neither package needs external files.
