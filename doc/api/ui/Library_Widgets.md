# Library widgets

**Header** `<bg2e/ui/LibraryWidgets.hpp>`

The widgets use the [catalog model and edit session](../db/Library.md). The
host owns the catalog lifecycle and connects scene operations to callbacks.

## LibraryBrowser

Bind a `std::shared_ptr<const lib::Library>` through `setLibrary` and call
`draw(ui)` in the host's window. The controls stay in a single fixed row
above scrollable content. Materials appear in a responsive grid with square
icon boxes of at least 64 logical UI units. PNG and JPEG icons fit their
boxes with the original aspect ratio.

- `setSearch` searches the entire catalog using display labels, IDs, and
  UUIDs. Hidden entries are filtered by default. Use `setShowHidden` to
  include them.
- Use `setCurrentGroup(nullptr)` for the root and `currentGroup()` to inspect
  the current group. The browser rejects foreign groups.
- `select(node, extend)` extends selection within one sibling list. Extending to another group replaces the selection.
  `clearSelection()`, `selection()`, and `visibleNodes()` provide selection
  and display state. Returned pointers are borrowed and must be used while
  their nodes and catalog are alive.
- Register `onOpenLibrary(path)`, `onInsertModel(model)`, and
  `onApplyMaterial(material)` to handle open, insert, and apply intents.
  The host loads or switches catalogs, realizes resources, and owns scene
  history. Leave the open callback unset for a fixed SDK catalog. The
  browser offers **Insert Model** for both BG2 and JSON model entries.
  The host decides how to instantiate each one.

## Copy a library path

In either application mode, right-click a read-only browser tile and choose
**Copy Library Path**. In the editor, select one entry and use **Identity →
Library path → Copy**. The editor displays the committed path until the ID
edit is applied. Both operations use [Library::idPath](../db/Library.md#get-a-path-for-a-catalog-entry)
and disable copying when there is no unique valid path. Searching and
group navigation do not change the path. Copying does not edit the catalog.

## LibraryEditor

Call `setSession` with the active `LibraryEditSession`. The built-in
`browser()` reads from that same session. Use `drawBrowser(ui)`,
`drawProperties()`, and `drawMaterial()` for separate layout regions and
call `drawDialogs()` once per frame outside them. `hasOpenDialog()` reports
whether an editor dialog is active. Property and material changes persist
when confirmed.

For a shared right panel, call `drawInspectorTabs(drawScene)` in place of
`drawMaterial()`. The callback draws the **Scene** tab. Selecting a single
catalog material opens **Material**. Users can return to **Scene** while
that same material stays selected. The host owns the scene widgets and
their read-only settings.

Call `setAddFromSceneEnabled(false)` before `drawBrowser(ui)` to disable
the action or submenu. The default is enabled. Composer
requires one selected document node and at most one selected submesh.
It checks again at export.

Use `onAddFromScene` to connect scene export. Pass the exported BG2 files to
`importModels`. Its optional shared `stagingOwner` keeps temporary exports
alive through collision review. `openResources()` opens resource review for
the active session.

For a session with a snapshot, **Edit → Import Prefab** imports a scene
document using its source resolver. **Add From Scene → As Model** uses the
existing owner export callback. Connect **As Prefab** with
`onAddPrefabFromScene(std::function<void(std::optional<lib::NodeHandle>)>)`.
The argument identifies the destination group or the catalog root when
empty. With this callback, both standalone and SDK sessions show the
submenu. Composer schedules a [portable prefab](../db/PortablePrefabFormat.md)
export at a renderer update boundary and publishes the completed package
to the catalog. Check the document, selection and catalog before committing.
Standalone sessions without this callback keep the single **Add From Scene** action.

## LibraryMaterialEditor

Access the embedded editor through `materialEditor()`. In a standalone
panel, use `setTarget(session, handle)` before calling `draw()`. The controls
follow the [scene material editor](Material_Editors.md) order and grouping,
with a checkbox per property to control inclusion in the patch. The editor
supports selecting textures from the catalog. The AO texture and its sampling
settings belong to the mesh and are excluded from library editor patches,
including new patches, captures from Scene, and patches saved after editing an
existing catalog material. The [file format](../../libraries/specification.md#material-modifiers)
still accepts these properties.

Provide `onGetMaterial` with a callback returning the effective drawable or
instance submesh attributes, or `std::nullopt` when unavailable.
`newMaterialModifier()` returns a patch based on the capture if available,
or on the defaults for a new [material draft](../utils/MaterialModifier.md#editable-material-patches).

## LibraryResourcesDialog

Call `open(session, parent)` to review resources and recover BG2 entries
into the optional parent group. The default destination is the catalog root.
Call `draw()` each frame while `isOpen()` is true. The dialog scans files in
the background, shows missing and unused entries, and can recover an existing
BG2 entry or delete selected unused files after confirmation. Coordinate all
catalog writes with the dialog and its in-flight operations.
In SDK review, entries without known callers can still be used by plugins.
An incomplete dependency scan [blocks cleanup](../db/Library.md#resource-analysis-and-cleanup).
