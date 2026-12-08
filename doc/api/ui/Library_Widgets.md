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
  history.

## LibraryEditor

Call `setSession` with the active `LibraryEditSession`. The built-in
`browser()` reads from that same session. Use `drawBrowser(ui)`,
`drawProperties()`, and `drawMaterial()` for separate layout regions and
call `drawDialogs()` once per frame outside them. `hasOpenDialog()` reports
whether an editor dialog is active. Property and material changes persist
when confirmed.

Use `onAddFromScene` to connect scene export. Pass the exported BG2 files to
`importModels`. Its optional shared `stagingOwner` keeps temporary exports
alive through collision review. `openResources()` opens resource review for
the active session.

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
