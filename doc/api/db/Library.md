# Library catalogs

Use `<bg2e/lib/Library.hpp>` for the CPU catalog model. Use
`<bg2e/db/library.hpp>` for file I/O, `<bg2e/db/LibraryEditSession.hpp>` for
editing, and `<bg2e/db/LibraryResourceManager.hpp>` for resource analysis and
cleanup. The [library specification](../../libraries/specification.md) defines
the JSON schema and the matching sibling directory for packaged resources.

For a first exercise with the template, see [SDK quickstart, part 3](../../sdk_quickstart_part_3.md).
The [application mode](../app/MainLoop.md#application-mode-and-library-lifetime)
determines which catalog the host provides.

## Catalog model

`bg2e::lib::Library::root()` and `GroupNode::children()` expose ordered
`NodeList` containers. Lists own nodes through `std::unique_ptr`. Use `at` for
indexed access, `append` or `insert` to transfer ownership, and `remove` to
take ownership back. Adding and moving owning pointers within a list preserves
the addresses of nodes still in the list. Removing a node invalidates its
`NodeHandle` and every descendant handle, even while the detached node is
alive. Reinsertion leaves old handles expired. Use handles on the catalog's
owning thread and check `get()` before use.

`Node` exposes the type, UUID, local ID, display name, hidden flag, icon
reference, and optional JSON metadata. An empty value passed to `setUuid`
generates a UUID. A null metadata pointer represents an absent field. A
`JsonNode` containing JSON null represents an explicitly present value.
`findByUuid` and `findByIdPath` search hidden nodes as well as visible nodes.
Use UUIDs for catalog identity. Serialized model links use the full,
case-sensitive ID path. `Library::hasUniqueIdPath(path)` is true only for
one complete match across all branches, including hidden nodes. A wrong-type
entry still counts as a match. Check the type separately.
Keep UUIDs unique throughout the catalog and IDs unique among siblings for
unambiguous lookup.

`ModelNode::file()` exposes its asset reference.
`MaterialNode::materialModifier()` returns the applicable partial material
patch and `hasMaterialModifier()` reports whether a patch is defined.
`textureReference(property)` exposes individual authored texture references,
including broken references omitted from the applicable patch.

`ResourceReference::path()` preserves the authored path. `status()` reports
`Unset`, `Available`, or `Broken`. `resolvedPath()` is empty for unset and
broken references. Paths read from a catalog resolve against its resource
directory. Relative paths passed to the public constructor resolve against
the process working directory.

### Get a path for a catalog entry

`std::string Library::idPath(const Node& node) const` returns the bare
ID path of a member, including hidden entries. It returns an empty string
for a foreign node, an invalid or missing segment, or an ambiguous full path.
The [library widgets](../ui/Library_Widgets.md#copy-a-library-path) use this
same check in SDK and standalone mode. For example, copy `primitives/sphere`
into a plugin field or pass it to [Node::spawnFromLibrary](../scene/Component.md#spawning-from-the-sdk-library).
Add `@library/` only when writing a logical model field in a scene or prefab.

## File I/O

`bg2e::db::loadLibrary(file)` returns a `LibraryLoadResult` with the catalog
and recoverable warnings. Loading reads CPU data and leaves asset realization
to the caller. `saveLibrary(library, file)` packages resources before
publishing the JSON and returns a `LibrarySaveResult` with warnings. A
`LibraryWarning` identifies the node UUID, property, and problem. Broken
resource references are saved as empty paths. Fatal read, parse, and write
failures throw. Serialize writers to the catalog and its resource directory.

## SDK catalog lifetime

Generated hosts construct `app::MainLoop` with an explicit `app::ApplicationMode`
before application initialization and plugin discovery. Existing one-argument
constructors use standalone mode. SDK startup opens the [default catalog](../base/PlatformTools.md#defaultlibrarypath)
and requires a version 1.2 library and its sibling resource directory.
Only SDK Composer has a live `libraryEditor()` for use on its owning thread.

For a host outside the generated workflow, `db::LibrarySnapshot::open(file)`
returns a `std::shared_ptr<const db::LibrarySnapshot>`. It validates the
existing catalog and resource directory without creating either. `path()`
returns the absolute catalog path. `read()` returns a `LibraryLoadResult`
with a catalog copy and warnings. Construct `LibraryEditSession(snapshot)`
to enable SDK editing. Its `snapshot()` changes on successful publication.
For a session constructed from a path, `snapshot()` returns null and editing follows the standalone policy.

Keep the shared pointer returned by `loop.librarySnapshot()` for a job.
Its `read()` method returns an independent catalog, including nested metadata.
On the owning thread, compare the retained pointer with `loop.librarySnapshot()`
before publishing results. Discard stale work. A snapshot preserves catalog
values, while resource paths still refer to files on disk. Standalone loops
return an empty pointer and leave session ownership to the host.

## Typed SDK lookup

Include `<bg2e/db/LibraryResolver.hpp>`. Construct one resolver per job. Its
default constructor captures the current application snapshot. It accepts
bare, case-sensitive ID paths, including hidden entries. A node reference
remains valid for the lifetime of the resolver. Lookup takes the first complete
ID match in catalog order. A type mismatch or broken file at that match raises
an exception even if a later entry has the same ID.

```cpp
bg2e::db::LibraryResolver catalog;
const auto& entry = catalog.node("models/doors/oak");
const auto geometry = catalog.modelFile("models/doors/oak");
const auto prefab = catalog.prefabFile("rooms/hall");
auto paint = catalog.materialModifier("finishes/blue");
paint.apply(attributes);
```

A model and a prefab are both `ModelNode` entries. The catalog's `file`
determines the physical path and extension. The modifier is an embedded patch
whose textures resolve against the catalog resource directory.

Use `@library/models/doors/oak` in a `Drawable.path` or
`DrawableInstance.path` field. The component retains its declared type.
Only BG2 geometry is accepted in these fields. Relative texture references
inside that model still use the BG2 directory. Metadata, plugin strings and
other resource fields do not participate in logical lookup.

`LibraryResolver::forDocument(file)` selects the application catalog only
for known project or packaged scene and library locations. When importing
from a different catalog, explicitly supply the source snapshot before
inspecting nodes or constructing the graph.

```cpp
auto source = bg2e::db::LibrarySnapshot::open(sourceCatalog);
bg2e::db::LibraryResolver resolver(source, file);
auto data = bg2e::db::readSceneDocument(file);
auto scene = bg2e::scene::Scene::deserialize(data, file.parent_path(), resolver);
```

The resolver exposes `snapshot()` and `document()`. Keep a named resolver
alive while using the reference returned by `node(idPath)`. The rvalue
overload is deleted. `LibraryResolver::isReference(value)` recognizes the
reserved prefix, including malformed forms such as bare `@library` and a
backslash separator. Use `resolveModel(value, base, nodeName, component)`
for validation and conversion to a physical path. Ordinary paths resolve
against `base`. Only a valid logical path can select a catalog BG2.

Use `resolver.sceneReferences(node, file.parent_path())` to inspect the
same document without building a graph. A missing source context produces
a diagnostic containing the document, node, component field and original link.

## Linked placements

SDK Composer inserts BG2 models with `db::instantiateLibraryBg2` from
`<bg2e/db/scene_bg2.hpp>`. Supply the resolved source, its parsed model and
the document cache. Every placement is a `DrawableInstance`. A cache hit
reuses geometry and each placement owns its appearance. The selected ID must
resolve to the selected node, including when a group name occurs twice.

`libraryReference()` returns the authored token and `libraryCatalogPath()`
identifies the source catalog. Use `retryResources()` followed by resource
preparation after recovering a missing file. Unknown source catalogs never
fall back to the current application's catalog.

See [instance serialization](../scene/DrawableInstanceComponent.md#linked-instances)
for the image callback and revision checks.

A complete SDK save preserves links to the same catalog and writes
[appearance differences](DrawableSceneFormat.md#what-the-writer-emits).
Explicit `Drawable` owners remain editable owners and export private BG2
files. A standalone complete save materializes resolved links as private
models and images. Supply the original catalog at load time and resolve all
links first. Reference-only serialization keeps logical paths in both modes.

## Edit session

`LibraryEditSession(path)` opens an existing catalog on the owning thread.
Use `path()`, `library()`, and `loadWarnings()` to inspect it. Use
`handle(node)` for session targets. Treat handles and metadata from the
session as borrowed inspection data and submit changes through the session so
the in-memory catalog and file stay synchronized.

- `createGroup` and `createMaterial` add entries. `updateNode` edits common
  fields and `updateMaterial` replaces a material patch. In `LibraryNodeEdit`,
  unset optionals preserve fields. An engaged metadata optional holding a
  null pointer clears the field.
- Pass `std::nullopt` as a parent to add entries at the root. A supplied
  parent must be a live group in the same session.
- In standalone sessions, use `planImport` to review eligible BG2 models and destination collisions.
  `importModels` commits the eligible subset when confirmed. A new collision
  or write failure aborts the transaction and removes its staged or published
  copies. `recoverModel` registers a BG2 file already in the resource directory.
- Use `reviewRemoval` to find removable siblings and nonempty groups in a
  selection. Pass the confirmed removable siblings to `removeNodes`.
  Removing entries leaves resource files on disk.
- `LibraryEditResult` returns warnings and handles for any newly added nodes.

A host can share the active catalog with a read-only browser while keeping
the session alive by constructing
`std::shared_ptr<const bg2e::lib::Library>(session, &session->library())`
from a live shared session.

## SDK model registration

A session constructed from a `LibrarySnapshot` uses shared registration.
Each explicit entry passed to `planImport` gets its own visible ModelNode
on `importModels`. Repeated uses of the same original share one physical
package. The entry name proposes a sibling ID. Package directories have
independent generated names.

File identity uses the normalized absolute path. Two copies at different
paths remain independent even if their bytes match. A known catalog link
retains its own ID path. During an edit session, importing the same external
path again can reuse a registered copy after checking the BG2 and every
dependency against it. Editing a texture at the source creates a new package
on the next import. The association with an external path lasts for the
session. After reopening, use an existing catalog link or its registered
physical path to identify that original. This keeps workstation paths out of
the distributed catalog.

For a detached prefab, use the following sequence on the owning thread.

1. Call `planPrefab(uses)` with a `LibraryGeometryUse` per placement. For a
   source link supply `sourceCatalog` and the bare `idPath`. For a live export
   supply a detached BG2, a unique document-scoped `liveIdentity`, its
   geometry `revision` and a read-only `currentRevision` callback. Keep the
   sources and callback targets alive through publication.
2. Use `plan.modelIdPaths()` in input order. Prefix each bare ID path with
   `@library/` in the detached document. Leave appearance on each placement.
3. Pass the chosen parent, plan and `LibraryPrefabImport` to `importPrefab`.
   Map each package-relative sidecar path to its source file. The result
   selects the visible prefab. The hidden root group `drawables` and its
   missing originals are created only when needed. Its metadata marker
   `bg2eGenerated` has the value `drawables`. A conflicting user group or
   duplicate reserved root ID prevents automatic additions.

The plan belongs to one session and catalog snapshot. Changes to the catalog,
live revision or inspected files require replanning. Publication installs
packages before replacing the catalog and rolls back new files and entries on
failure. Standalone import still creates independently extractable packages.

## SDK prefabs

Composer's **Add From Scene → As Prefab** creates a ModelNode pointing to a
[portable package](PortablePrefabFormat.md) in both catalog modes. The
package embeds geometry, including originals for instances outside the
branch. `LibraryResolver::prefabFile` accepts both `.bg2prefab` and legacy
scene JSON. `LibraryPrefab::instantiate` loads portable packages from disk
on each insertion. Its optional parsed document applies only to legacy JSON.

### Legacy linked prefabs

Include `<bg2e/db/LibraryPrefab.hpp>`. The SDK **Import Prefab** command
and the following conversion APIs produce a ModelNode pointing to a scene
JSON file. Its geometry consists of `DrawableInstance` records with
logical paths to BG2 entries. Each insertion creates a fresh tree. Changing
the prefab later affects subsequent insertions. The shared model links in
previous insertions remain active.

```cpp
auto source = bg2e::db::LibraryResolver::forDocument(sceneFile);
auto result = bg2e::db::LibraryPrefab::importFile(editor, parent, sceneFile, source, "Entry hall");
bg2e::db::LibraryResolver catalog(editor.snapshot());
const auto id = result.added.at(0).get()->id();
auto hall = bg2e::db::LibraryPrefab::instantiate(catalog, "rooms/" + id, documentCache);
sceneRoot->addChild(hall);
```

`LibraryPrefab::readDocument(file)` parses a prefab into a JSON tree.
The full call `instantiate(catalog, idPath, cache, progress, parsed)`
accepts an optional scene progress callback and an optional previously
parsed document for that entry. It copies supplied JSON before constructing
the subtree. Omit the last three arguments for a detached CPU tree.

The example assumes the parent is the root-level group `rooms`.
The returned handle supplies the actual sibling ID. For a foreign scene
with logical references, construct the source resolver explicitly with its
original snapshot. File conversion uses CPU inspection. Omit the cache when
instantiating to receive an unrealized tree. Register the component factories to load their data. Missing providers
produce warnings and the remaining subtree loads.

At a stopped renderer update boundary, call
`LibraryPrefab::importSubtree(editor, parent, selectedNode, engine, name)`
to capture live geometry and appearance. Organizational roots and instances
without their owners are valid. The exporter keeps mesh coordinates and writes
the submesh matrix on each placement. It never publishes an export alias to
the document cache. Composer uses the portable exporter for
**Add From Scene → As Prefab**.

The converter copies recognized replacement images, environment images,
text material files, fonts and notices into the prefab package. It preserves
component records and plugin strings. Opaque plugin-specific asset paths and
node references require an explicit integration. The converter rejects
geometry builders, nested prefab records and the unsupported component
reference fields `nodeId`, `nodeIds`, `targetNodeId` and `sourceNodeId`.
Document camera and player selections are excluded. Node IDs are regenerated
at insertion. The loader skips individual components with missing
providers, invalid geometry targets or unavailable or external sidecars.
It continues through sibling components and descendants.

## External SDK example

In a generated Workshop project, put an existing textured BG2 with at least
one submesh and its sidecars under `content/library/library/p17/`. The
example assumes the model path is `p17/item.bg2`. Start with this
`content/library/library.json` in a disposable project.

```json
{
  "fileType": "vwgl::library",
  "version": "1.2",
  "root": [
    {"type":"group","id":"parts","children":[
      {"type":"model","id":"latch","file":"p17/item.bg2"}
    ]},
    {"type":"model","id":"gate","file":"assemblies/42.json"},
    {"type":"material","id":"brass","materialModifier":{"metalness":0.9,"roughness":0.25}}
  ]
}
```

Save the following prefab as `content/library/library/assemblies/42.json`.

```json
{"scene":[{"name":"Gate","children":[{"name":"Handle","components":[
  {"type":"Transform"},
  {"type":"DrawableInstance","path":"@library/parts/latch"}
]}]}]}
```

Insert **parts/latch** into both `content/scene/lamp/lamp.json` and
`content/scene/yard/yard.json` in Composer. Each scene saves the same
`DrawableInstance.path` as Handle. Apply **brass** only in the yard. The
lamp scene retains its original appearance. Each document can have its own
cache and both use the same physical package.

The application can also place both entries from C++ at a stopped renderer
update boundary. Supply the active scene root and its shared drawable cache.
Request a redraw after the edit.

```cpp
#include <bg2e/db/LibraryPrefab.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/db/scene_bg2.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <memory>
#include <stdexcept>

void addWorkshopParts(bg2e::scene::Node& root,
    const std::shared_ptr<bg2e::draw::DrawableCache>& cache)
{
    bg2e::db::LibraryResolver catalog;
    const auto path = catalog.modelFile("parts/latch");
    std::unique_ptr<bg2e::db::Bg2Mesh> mesh(bg2e::db::loadMeshBg2(path));
    if (!mesh || !cache)
    {
        throw std::runtime_error("Expected a loaded latch model and document cache");
    }
    auto part = bg2e::db::instantiateLibraryBg2(catalog, "parts/latch", path, *mesh, *cache);
    auto gate = bg2e::db::LibraryPrefab::instantiate(catalog, "gate", cache);
    auto* instance = part->drawableInstance();
    if (!instance->submeshesCount() || !catalog.materialModifier("brass").apply(instance->material(0)))
    {
        throw std::runtime_error("Cannot apply brass to the latch");
    }
    instance->prepareResources(cache->engine());
    if (!instance->resourcesLoaded())
    {
        throw std::runtime_error("Cannot prepare the latch material");
    }
    root.addChild(part);
    root.addChild(gate);
}
```

The latch inside the expanded gate keeps its own appearance. The package
includes **gate** and **brass** even if only application code requests them.
During release checks `LibraryResourceManager::verifyPackage(libraryPath, sceneRoot)` inspects the
staged catalog and logical links across the supplied scene tree after plugin
registration. Pass the physical scene directory. The read-only check returns void
and throws on validation failure. Provider-specific files in opaque fields need a separate check.

## Resource analysis and cleanup

`LibraryResourceManager::analyze(libraryPath)` returns an absolute catalog
path, referenced and missing resources, unused files with byte sizes, and
warnings. Entry paths are relative to the catalog's resource directory. The
scan follows recognized dependencies of model formats such as BG2, VWGLB,
OBJ/MTL, and glTF. Arbitrary metadata does not declare dependencies.

SDK Composer uses one project session in both workspaces. Its menus,
toolbar and shortcuts omit catalog switching. The **Library** workspace
offers **Window > Library Resources** for manual review. Insertion checks
`Library::hasUniqueIdPath` before binding an ID. Two groups can share an ID
when only one branch supplies the complete path. Direct runtime lookup
continues to select the first complete match.

`analyzeShared(libraryPath)` enables SDK review without a running host.
`analyze` selects this behavior for the active SDK catalog. Review follows
hidden models, prefab placements, BG2 textures and prefab sidecars. It
reports invalid ID segments, duplicate siblings, wrong target types and
cycles. For the project layout it also checks saved JSON scenes under
`content/scene`. ID edits and removals return warnings for surviving
prefabs and saved scenes whose bindings break or change files. Unsaved
edits, other search roots and dynamic plugin lookups are outside this scan.

`LibraryResourceAnalysis::sharedCatalog` records which review policy to
repeat before cleanup. `LibraryResourceFile::modified` records the reviewed
modification time alongside the size. `entriesWithoutKnownCallers` is informational. Registered files stay
protected even when the only caller is a plugin. Incomplete SDK dependency
inspection, including unknown prefab components, sets `cleanupBlocked`
and withholds deletion candidates. A plugin can
[declare a file-free component](../plugin/ComponentRegistrar.md#components-without-file-references)
when all its serialized forms meet that contract. Fix the issue and repeat the review.

Pass selected reviewed unused paths to `createCleanupPlan(analysis, paths)`.
Review warnings before selecting files.
`executeCleanup(plan)` rechecks references, file sizes and modification times
and returns deleted relative paths and individual errors. Successful
deletions remain in effect if another file fails. Serialize edits with
analysis, recovery, and cleanup, then refresh the inventory. External
writers are unsupported during review and execution.

See the [library widgets](../ui/Library_Widgets.md) for UI integration and
[Composer](../../apps/draw_composer.md#scene-volume-library-and-simulation-workspaces)
for the application workflow.
