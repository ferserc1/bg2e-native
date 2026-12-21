# Complete draw resource IO

Include `<bg2e/db/scene.hpp>`, `<bg2e/db/scene_bg2.hpp>`,
`<bg2e/db/scene_gltf.hpp>` and `<bg2e/db/mesh_obj.hpp>`, or `<bg2e/db/all.hpp>`.
These explicit `draw::Engine&` operations are synchronous. Stop frame recording
and background submissions before calling them, and keep the Engine alive until
all loaded objects and textures have been released. The editor executes ordinary
IO in `prepareFrame`, before frame acquisition; its close callback also runs
between frames and drains the device before saving.

## Loading

- `loadSceneBg2(path, engine, progress)` returns a model Node with its draw
  drawable, identity Transform, input/output chain joints and resolved source.
- `instantiateLibraryBg2(resolver, idPath, source, model, cache, onProgress = nullptr)`
  returns a realized node with an identity Transform, any input/output joints
  and a linked `DrawableInstance`. Pass a bare ID, the exact path returned by
  `resolver.modelFile(idPath)`, the parsed `Bg2Mesh` and the document’s
  `draw::DrawableCache&` from `engine.createDrawableCache()`. Missing
  geometry, mismatched material counts, a changed source or failed realization
  raise an exception. See the [complete example](Library.md#external-sdk-example).
- `loadDrawableObj(path, engine, onTextureLoaded)` returns a realized draw
  drawable. The common tinyobj geometry reader triangulates faces, generates
  absent normals/tangents and groups consecutive faces by shape and material.
  MTL files resolve relative to the OBJ; texture references resolve relative to
  each MTL. Diffuse/alpha, metalness, roughness (or an Ns approximation), normal,
  ambient and emission maps populate the engine's six material slots. Names,
  groups, scales and clamp addressing are retained. Separate opacity maps,
  height-to-normal conversion, texture offsets and turbulence require conversion
  before import and raise an error. A missing MTL raises an error.
- `loadGltf(path, engine, progress)` returns an owning shared Node. The CPU
  cgltf parser is shared with readGltf. Realization imports the selected
  scene's static mesh hierarchy, local matrices, two UV sets, PBR color and
  metallic/roughness maps, normal/AO/emission maps, alpha mode and sampler settings.
  Embedded images are decoded once, written to temporary PNG reload/export sources,
  and registered as decoded pixels in a shared draw ImageLoadContext. Initial GPU
  realization does not reread those PNGs. External image paths are retained without
  PNG conversion. Compatible GPU images are reused across imported slots and
  Drawables, while texture settings and samplers remain independent. Materials follow the
  engine's scalar emission model, rather than a separate RGB emission color.
  The draw importer rejects skins/animations, morph targets, cameras/lights,
  non-triangle primitives, unrepresentable material extensions, colored emission
  factors, normal/AO strengths and UV offset/rotation. Indexed positions, normals
  and UV0 are required by the shared parser. Convert unsupported features before
  import; this is a static model importer, not a general glTF transcoder.
- `loadScene(path, engine, progress)` builds the registered typed graph, resolves
  [camera and player references](DrawableSceneFormat.md#node-ids-and-scene-selections)
  and calls its virtual draw `loadResources`. BG2/VWGLB and OBJ Drawable references are
  realized with that context. Import a glTF hierarchy through `loadGltf` first,
  then save it as a scene. A hierarchy cannot be represented by one Drawable
  resource reference. Resource realization requires the initialized draw Engine.

Callbacks report synchronous parsing/resource work. OBJ texture counts are
estimated during scene realization and may increase as resources are discovered.
Schema-only and raw IO remain [separate operations](SceneReferences.md): neither
requires a device nor exports any referenced image.

BG2 and OBJ Drawable loading also reuse file-backed images across their slots and
materials through a local [ImageLoadContext](../draw/ImageLoadContext.md). Reuse
does not require enabling the optional whole-texture TextureCache. The context
retains CPU pixels only for its scope; later reloads read filesystem sources again.
Progress callbacks remain slot/resource progress, not unique-image upload counters.
Uploads/mipmap generation are still synchronous; GPU batching is future work.

## Saving a complete resource generation

```cpp
if (!bg2e::db::saveScene(root.get(), engine, outputDirectory / "model.json"))
{
    std::cerr << "Complete scene export failed; existing document retained.\n";
}
if (!bg2e::db::storeDrawableBg2(outputDirectory / "model.bg2", engine, modelNode.get()))
{
    std::cerr << "Complete model export failed.\n";
}
```

These engine-aware save functions return bool and are noexcept: false reports a
logged failure. Complete scene saving also exposes a SceneSaveReport overload;
true with warnings means a recoverable partial save, not a fully saved editor
state. Check both bool and report before declaring success; a try/catch alone
cannot detect either condition. The example fragment assumes live root/engine/
modelNode and includes `<iostream>`. Destination parents are created by export.
Ordinary model export requires realized drawables owned by the supplied Engine and no unresolved
pending texture updates. It snapshots live material attributes. Only explicitly
assigned textures are persisted: missing slots remain absent and the renderer
recreates its neutral placeholders. The publisher deduplicates filesystem images by canonical source path
within a save. Distinct directories can contain different images with the
same filename. A source already beside the document can keep its name when
the destination is available.
Procedural and GPU-only assigned images use synchronous readback to standard PNG
(RGBA8) or Radiance HDR (RGBA32F). Only mip zero of 2D images is exported;
other GPU formats and cubemaps fail explicitly. Authored mipmaps are not preserved.

Sampler settings, color interpretation, UV sets/scales/channels/inversion and
`IndirectTextureMode` travel in material JSON. The AO slot retains linear RGB
bakedGI/bakedAO semantics. BG2 stores independent submesh names, material names,
groups and visibility; repeated named material definitions retain separate edits.
Drawable transforms are baked into exported geometry, while scene Node transforms
remain in the graph. Tangents are regenerated on BG2 reload. Input/output joint
values accompany model resources and scene components.

Scene export calls each component's virtual `serializeReferences`, preserving
custom fields implemented by that hook. Registered schema creators and draw
`loadResources` remain authoritative when loading. Unsupported serializers fail the complete save (logged false);
raw document IO is the route for preserving unregistered representations. Custom
components with external resource types must provide their own resource export
contract. Environment source images are copied without re-encoding. Runtime
editor fixtures should set `ignoreSerialization`; ignored Drawables are not
exported. Temporary Drawable paths are exchanged and restored without allocation,
including on a serialization failure. Embedded text material descriptions may be
temporarily exchanged at the stopped IO boundary; exact authored descriptions,
source paths, policy and revisions are restored on success and failure.

Ignored runtime editor helpers do not block single-model export. BG2 alone
accepts one enabled, non-steady model node with an identity Node
Transform and only Drawable/Transform/chain-joint components. Use a scene document
for hierarchies, non-identity Node transforms, node flags or custom components.
The standalone model's display name follows its output filename; scenes preserve
Node and drawable display names separately from generated resource filenames.

A unique staging directory is created beside the destination. Intended model
files are replaced with rollback backups; independent collision copies reserve
unused destinations. Generated assets receive unique names.
The publisher reserves destinations before installing sidecars. New sidecars publish before the
main model/scene document, whose final replacement is atomic. Failure rolls back
owned replacements/new sidecars and preserves prior complete files where possible;
resource failures that permit recoverable JSON publication are reported as
warnings rather than complete success. The
filesystem must support same-filesystem atomic replacement. If native hardlink
publication is unavailable, exclusive resource reservation plus copy is used;
unique resources still cannot clobber previous generations. This is publication
atomicity, not a power-loss durability guarantee. Old generations
remain on disk: export deliberately does not delete possibly shared resources.
Keep the main file and its generated sidecars together when moving a document.

Standard images are decoded by the ordinary image loader. Proprietary texture
archives are no longer supported; existing archives require external conversion.

The [manual resource probe](../../../tests/draw/resource_io/README.md) checks
GPU-only HDR mip-zero export, placeholder exclusion, image publication, metadata
round-trip and rollback. Compilation, backend execution
and editor interaction validation are project-lead tasks; no execution evidence
is implied by these source contracts.

## Editable text and font assets

`DrawableComponent::requiresBg2Export() const` defaults true. Export checks it
**before** model snapshot/texture collection/BG2 allocation/resourcePath changes.
TextComponent is a sibling renderable with its own false query and explicit
export exclusions; its virtual serializer still runs, embedding
`text` and conventional `material` objects plus size/aspect/pivot. Entire-component
ignoreSerialization instead omits the component. `storeDrawableBg2` and Composer
model export refuse Text rather than wrapping/baking it as an ordinary drawable.

The generated albedo source is omitted from both references and assets. Its
sampling/UV/scale metadata survives through settings-only material records;
TextComponent creates its procedural source before restoring those settings and
ignores any incoming albedo source reference before it can be opened. Other
material textures/settings remain conventional. Ignored texture sources are
skipped before image cloning/readback/export, not only hidden in JSON.

Complete saving copies TextFontComponent font files and notices byte-for-byte,
retaining extensions. Explicit declaration `notices` persist in JSON; when absent,
the exporter recognizes adjacent OFL.txt, LICENSE/LICENSE.txt/LICENSE.md, COPYING,
NOTICE/NOTICE.txt and README.md. This includes canonical Didact Gothic's full OFL
and pinned provenance record. No discovered notices emits a warning to supply
required notices/verify redistribution rights, not an invented license. Missing
fonts, required images or explicitly supplied notices produce save-report warnings
or false/status/rollback when no recoverable complete references exist;
reference-only saving can retain missing filesystem paths.
Loading such a font later warns and omits dependent text, not the rest of a scene.

Font/notice/embedded filesystem-image copies use full canonical source-path
identity and unique generation/sequence filenames, preserving extensions, so
equal basenames do not alias. Embedded non-albedo procedural images are encoded
from CPU pixels as PNG. Old generations remain on disk.

Save, Save As and copying a complete scene to another directory serialize relative
to the private resource generation, rewrite references for publication beside the
destination document, and publish the main file last. Authored live paths are
restored even on success; the reopened destination uses its packaged copies.
Schema-only save rewrites lexical relative references to its target directory but
copies no assets. Failed/null Text/TextFonts serialization propagates through
Node to prevent silent data loss. Unavailable text GPU realization alone does
not discard the editable paragraph/material; complete saving still requires the
referenced external files to be copyable.

See [TextComponent](../scene/TextComponent.md), [font declarations](../scene/TextFontComponent.md)
and [font licensing](../base/TextFont.md#security-and-licensing).

## Model editor bake integration

The draw model editor automatically applies completed bake output from a temporary
filesystem texture (linear RGB8 PNG by default, standard Radiance HDR for float
output). Temporary bake images have unique filenames. Complete save copies those
source files into the destination, preserving the
linear UV2 baked-AO/GI material metadata. A saved model does not depend on the
original temporary path. Reference-only serialization is not a replacement for
this resource materialization. See the [editor workflow](../../tutorials/draw/model_edit.md).

## Preparing imports without a graphics context

`readGltf(path)` returns an owning `GltfDocument` containing the parsed file and
loaded CPU buffers. `loadGltf(document, drawEngine, progress)` realizes the static
scene using that snapshot. Its private opaque parser storage keeps cgltf types
out of public headers. Image decoding, material/vertex conversion and resource
realization still run during the stopped high-level operation.

`readObj(path)` returns an `ObjMesh` with CPU mesh, MTL attributes, submesh names
and groups. `loadDrawableObj(model, drawEngine, callback)` copies its editable mesh
and texture descriptions before upload. `loadMeshBg2(path)` remains the existing
CPU reader; `loadSceneBg2(path, const Bg2Mesh&, drawEngine, progress)` realizes that
model, including chain joints. Existing path-taking draw overloads delegate to
these parser/realization boundaries; all realization overloads use draw.

These CPU readers can run on an owned worker with independent inputs. They do
not touch a live scene, graph factories or GPU objects. Consume their completed
results after joining/synchronizing the worker, using a stopped initialized draw
context. Prefab workers can use `readSceneDocument`; graph deserialization and
`Node::loadResources` stay with the application main thread. Texture and prefab
resource paths are resolved during realization, so external files must remain
available. Applications own job cancellation, document/destination validity,
publication rollback and renderer/bake/selection invalidation; parser results are
not a background GPU-loading or immutable filesystem snapshot API.

## Standalone batch boundary

The [bake writer](../bake/LightmapOutputWriter.md) reuses complete bool-checked
model snapshots inside private per-target directories, then publishes a complete
batch manifest last. Complete single-document DB publication by itself does not
supply that source-protection/overwrite/multi-target transaction. Generic image/file publication is documented in [FileIO](FileIO.md).

## Shared-resource export and save reports

For serialized fields and image paths as read back by an importer, see the
[drawable scene format](DrawableSceneFormat.md).

`db::loadCachedDrawableBg2(path, cache, callback)` and its Engine overload explicitly
opt into [resident identity reuse](../draw/DrawableCache.md). Ordinary standalone
`loadDrawableBg2` still returns independent geometry. Scene owners register
exclusive ownership; repeated legacy owners receive independent copies/paths.

Complete scene save collects one operation-local entry per used resource identity.
Each privately used model exports once with owner properties when present, immutable original
definitions otherwise. Instances never independently export the shared model.
Their ordered material images/settings serialize in component JSON. Published
submesh bases rebase instance matrices without mutating live geometry. BG2
snapshots reference existing staging images; instance JSON names final image paths.

`saveScene` takes its catalog from the current application. SDK saves keep
same-catalog `DrawableInstance` links and publish only local overrides
and replacement images. Explicit owners remain private exports. A private
use of the same geometry may require its own BG2. A standalone complete
save materializes resolved shared resources. Reference-only saves preserve
[logical paths](SceneReferences.md#source-catalog-during-deserialization).

Composer's internal `db::detail::saveEditableScene(root, engine, path, report, catalog)`
overload in `<bg2e/db/detail/EditableScene.hpp>` takes an explicit
`std::shared_ptr<const LibrarySnapshot>`. The four-argument overload uses
the application's current snapshot. The editor must reject stale work.
A foreign catalog or a changed model binding cannot silently redirect
the original link.

The report-taking overload is `saveScene(root, engine, path, progress, report)`,
where `SceneSaveReport` has `warnings` and `error`. True with no warnings is a
complete save; true with warnings means recoverable JSON was written and an editor
must remain dirty. False means no document was published. Composed operations
aggregate resource failures, retain authored references/pending destinations and
reuse previous complete models only when their dependencies remain complete.
A missing required reference with no complete target prevents publication.
Composer shows the report, retains the scene and refuses close/replacement after
an incomplete save. No save implicitly removes disk or cache resources.
