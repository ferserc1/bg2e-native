# Scene representation and draw resource loading

Headers: `<bg2e/db/scene.hpp>`, `<bg2e/db/mesh_obj.hpp>`,
`<bg2e/db/mesh_bg2.hpp>`, `<bg2e/scene/Component.hpp>`.

`readSceneDocument`/`writeSceneDocument` preserve raw JSON, including unknown
fields/components, without constructing a graph or opening referenced assets.
`loadScene(path)` builds typed CPU attributes and unresolved references;
`saveSceneReferences(root, path)` serializes references without GPU export.

Typed loads restore saved node IDs and resolve the configured camera and
player after building the tree. Missing or empty IDs receive fresh UUIDs.
For duplicate IDs, the first node keeps the ID and subsequent nodes receive
new UUIDs with a warning. A typed save persists these repairs. The writer
rejects duplicate IDs in the output tree. See the [scene format](DrawableSceneFormat.md#node-ids-and-scene-selections).

Loading the same document twice produces two trees with matching saved IDs.
Before combining trees, ensure their IDs are disjoint. Composer handles this
during [prefab import](../../apps/draw_composer.md#node-ids-and-imported-references).
Component strings that store node references may need manual updates.

Its signature is `bool saveSceneReferences(scene::Node* root,
const std::filesystem::path& filePath, scene::SceneProgressCallback onProgress = nullptr) noexcept`.
Check false before reporting success. It writes a private staged representation
relative to the final target directory and replaces the document atomically last;
serialization/callback/write failure leaves an existing document unchanged. It
copies no assets. This transactional graph save is separate from the lower-level
raw `writeSceneDocument`, which writes the supplied representation directly.
Unregistered component types warn and are skipped; loading continues with later
components and child nodes. The draw-engine factory also returns null for such
types without attempting resource loading. Typed saves do not preserve skipped
component JSON; use raw document IO for a lossless unknown-data round trip.
Missing schema constructors and malformed/untyped entries also warn/skip.
Registered constructor contract violations, parser and resource failures remain
errors rather than silently loading production resources. Components implement graphics-free `deserialize(data, path)`
and `serializeReferences(path)`; `loadResources(draw::Engine&, progress)` is the
separate realization stage.

Text and font components have explicit recovery boundaries: missing fonts,
malformed text/layout parameters and text backend failures warn/use defaults or
transparent output without aborting the rest of a scene. Graphics-free parsing
constructs all declarations/paragraphs first. Node::loadResources prepares the
owning Scene's complete font registry before any text, regardless of declaration
node order; Composer's incremental loader likewise retains a private resource
Scene. Detached font-bearing subtrees need an owning Scene before realization.
See [registry](../scene/Scene.md#text-font-registry).

Text embeds its paragraph and conventional material as JSON objects. Generated
albedo source references are never read/exported; sampling-only metadata remains.
Nonignored non-albedo procedural images require complete saving rather than empty
filesystem references. Null Text/TextFonts serializers fail the graph save rather
than silently dropping authored data. See [editable resource packaging](DrawResourceIO.md#editable-text-and-font-assets).

`loadScene(path, drawEngine)` realizes supported references synchronously using
that context. Production Engine overloads are removed. `loadDrawableObj(path,
drawEngine)` reuses CPU geometry parsing and imports supported MTL maps/settings.
`loadDrawableBg2(path, drawEngine)` realizes supported geometry/material resources.
[Complete draw resource IO](DrawResourceIO.md) adds static glTF import, standard
image copying, assigned GPU-only mip-zero PNG/HDR export and transactional
scene/model publication. Runtime placeholders are excluded. It requires
an explicit draw Engine and remains separate from reference-only saving. Raw
preservation is broader than typed component construction.

Stop scene/GPU producers for realization or replacement, retain Engine/device
until resources are released. Use DrawableComponent::drawable() for owners and
DrawableRenderComponent for generic owner/instance/text consumers.
See [draw resources](../draw/Resources.md).

## Playback validation

Pass the result of `readSceneDocument(file)` and the same JSON path to
`bg2e::db::validateSceneForPlayback(document, file, error)`. It returns
false with a diagnostic on failure. Register project components first.
The Player uses this optional check before replacing a running scene.
Existing document readers and typed loaders keep their validation rules.

The check inspects node and component records, resolves the enabled camera
and checks its projection. It also checks file metadata for direct references
recognized by the library resolver. It constructs no scene graph, invokes
no component factories and loads no models, textures or fonts. Corrupt asset
contents, dependencies embedded in models and plugin-specific loading errors
can still cause a later failure.

## Source catalog during deserialization

The overloads below pass the same `const db::LibraryResolver&` through
the graph. Use them when loading a foreign project or a document outside
the application’s known resource roots. Pass the directory containing the
input document as `basePath`. The [resolver example](Library.md#typed-sdk-lookup)
shows how to supply the original snapshot.

| Entry point | Scope |
|---|---|
| `scene::Scene::deserialize(data, basePath, resolver, progress = nullptr)` | Build a CPU scene and restore document selections. |
| Internal `scene::Node::deserializeTree` | Scene passes its ID-to-node map and resolver through the private traversal. Call the public Scene overload above. |
| `scene::ComponentFactoryRegistry::create(data, basePath, resolver, nodeName)` | Create the registered component and supply source context for model fields. |
| `DrawableComponent::deserializeModel(data, basePath, resolver, nodeName)` and `DrawableInstanceComponent::deserializeModel(...)` | Read model paths and preserve the declared owner or instance type. |

The node name identifies the source of a diagnostic. The lookup key for
a file is its path. Custom component strings, node UUIDs and texture fields
keep their existing semantics. `saveSceneReferences` preserves logical
model tokens and copies no resources. Use [complete export](DrawResourceIO.md)
to package private assets.

## Detached scene roots and custom component copies

`scene::Scene::releaseSceneRoot()` returns the entire root as a shared pointer,
clears its Scene back-pointer and the old Scene's camera, player, environment and light references,
and leaves `rootNode()` null. Adopt the result into another Scene/container before
using Scene update or camera APIs again. Single-root consumers may detach exactly
one synthetic wrapper level; multiple-root files retain the complete container.

`Node::getComponent<T>()` prefers an exact type, then an ordered compatible
subclass. Player controller lookup uses the first compatible controller in component order, including the base class. Schema constructors must produce detached objects with the registered
`typeName`; the draw route still invokes graphics-free deserialize followed by
`loadResources(draw::Engine&)`, never a production creator. `Node::clone()` rejects
null/shared/owned/sliced component copies and preserves common priority/serialization
flags. User subclasses must override inherited slicing clones and implement their
reference/resource hooks.

Camera component clones now independently copy their projections through virtual
`math::Projection::clone()`. Perspective/optical projections implement it; custom
projection subclasses must return their own concrete type. Perspective schema IO
retains FOV/near/far. Unsupported serialized base Camera projection types fail
explicitly; a custom Camera component needs its own parser for custom formats.
See [Composer document IO](../../apps/draw_composer.md#documents-and-imports)
and [manual checks](../../../tests/draw/composer_io/README.md).

## Shared-resource components and recovery

For exact component keys, material overlays and path resolution, see the
[drawable scene format](DrawableSceneFormat.md).

DrawableRenderComponent is the shared read/appearance base of model owners,
instances and Text. Node::drawable remains owner-only; use drawableRender or
drawableInstance for their respective contracts. DrawableInstance JSON remains in
Node component arrays, with `path`, `rayTracingEnabled` and
ordered `submeshes` containing independent `material`, local `transform`, `name`,
`groupName` and `visible`. The node's `Transform` component controls placement.
No unused resident cache list is serialized.

Instance properties overlay originals by index. Missing values use originals,
excess entries are truncated and missing entries are filled with warnings.
Unresolved binding/material state retains references and authored appearance;
invalid direct assignments preserve the prior component. Repeated legacy owner
paths remain independent owners with separate identities/export destinations;
instances referencing that path keep the first shared resource.

Composer incremental Open isolates recoverable drawable resource failures,
continues valid resources and reports accumulated warnings after transactional
adoption. Pending independent copies remain visible as diagnostics. Cleanup's
internal reload rejects unresolved-resource warnings before deletion. These
application policies do not weaken arbitrary registered parser/constructor errors
or make standalone bake source failures nonfatal. Complete export uses the
[resource coordinator](DrawResourceIO.md#shared-resource-export-and-save-reports);
reference-only saving never materializes a shared model or image.
