# Library catalogs

Use `<bg2e/lib/Library.hpp>` for the CPU catalog model. Use
`<bg2e/db/library.hpp>` for file I/O, `<bg2e/db/LibraryEditSession.hpp>` for
editing, and `<bg2e/db/LibraryResourceManager.hpp>` for resource analysis and
cleanup. The [library specification](../../libraries/specification.md) defines
the JSON schema and the matching sibling directory for packaged resources.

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
Use UUIDs for durable references and full slash-separated paths for ID lookup.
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

## File I/O

`bg2e::db::loadLibrary(file)` returns a `LibraryLoadResult` with the catalog
and recoverable warnings. Loading reads CPU data and leaves asset realization
to the caller. `saveLibrary(library, file)` packages resources before
publishing the JSON and returns a `LibrarySaveResult` with warnings. A
`LibraryWarning` identifies the node UUID, property, and problem. Broken
resource references are saved as empty paths. Fatal read, parse, and write
failures throw. Serialize writers to the catalog and its resource directory.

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
- Use `planImport` to review eligible BG2 models and destination collisions.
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

## Resource analysis and cleanup

`LibraryResourceManager::analyze(libraryPath)` returns an absolute catalog
path, referenced and missing resources, unused files with byte sizes, and
warnings. Entry paths are relative to the catalog's resource directory. The
scan follows recognized dependencies of model formats such as BG2, VWGLB,
OBJ/MTL, and glTF. Arbitrary metadata does not declare dependencies.

Pass selected reviewed unused paths to `createCleanupPlan(analysis, paths)`.
Warnings remain visible during review and require no override.
`executeCleanup(plan)` rechecks the selections against current references
and returns deleted relative paths and individual errors. Successful
deletions remain in effect if another file fails. Serialize edits with
analysis, recovery, and cleanup, then refresh the inventory. External
writers are unsupported during review and execution.

See the [library widgets](../ui/Library_Widgets.md) for UI integration and
[Composer](../../apps/draw_composer.md#scene-volume-library-and-simulation-workspaces)
for the application workflow.
