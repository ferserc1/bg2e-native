# WorkspaceCollection

Headers `<bg2e/ui/Workspace.hpp>`, `<bg2e/ui/WorkspaceMask.hpp>` and
`<bg2e/ui/ActionDefinition.hpp>`. [Workspace](Workspace.md) lays out one set of
windows. `WorkspaceCollection` selects one registered workspace and projects
the application's action catalog into menus, toolbars and shortcuts.

## Slots and action registration

- `WorkspaceMask` is a 32-bit bitmask. The named bits run from `Workspace0`
  to `Workspace31`. `WorkspaceAll` matches every slot.
- `registerWorkspace(slot, workspace)` borrows a workspace that must outlive
  the collection. A slot must be a single nonzero bit and may be registered
  only once. Registration does not activate it.
- `activate(slot)` selects a registered slot. Selecting the current slot
  succeeds; an unregistered or composite slot returns false. Before the
  first activation, `activeSlot()` returns zero and `activeWorkspace()`
  returns null. The application draws the active layout.
- `registerActions` accepts a span or initializer list of immutable
  definitions. `ActionDefinition::workspaceMask` defaults to
  `WorkspaceAll`. Combine bits for a shared action. A zero mask, duplicate
  ID, malformed definition or effective shortcut collision in overlapping
  masks rejects the whole batch. The same key chord can be used by
  different actions in disjoint workspaces.

## Dynamic submenus

Register a provider between action batches before configuring the toolbar.
The order of registration determines the position within the parent menu.

```cpp
workspaces.registerDynamicSubmenu("File", "Recent", Workspace0, [weakEditor]
{
    std::vector<DynamicMenuEntry> items;
    if (auto editor = weakEditor.lock())
    {
        for (const auto& file : editor->recentFiles())
        {
            items.push_back({file.label, [weakEditor, file]
            {
                if (auto owner = weakEditor.lock())
                {
                    owner->open(file);
                }
            }});
        }
    }
    return items;
});
```

The provider runs when the submenu opens. Its entries remain stable until
the next opening and do not register shortcuts or customizable toolbar items.
An empty callback draws a disabled entry. Registration returns false for a
missing provider, zero mask, blank label or empty path segment. Use `|`
between nested parent names.

## Projection and shortcut binding

Call `configureToolbar(slot, toolbar, layout)` with a registered slot and
a fresh toolbar. It installs the slot's eligible catalog and menu
definitions. Action IDs in the supplied left and right layout must be known
and unique across both sides. Ineligible actions and redundant separators
are filtered. Eligible actions omitted from the layout can still appear in
menus, the customization catalog and keyboard dispatch. Actions without a
menu path can be placed in the toolbar. Batch menu separators are trimmed
after workspace filtering.

The overload accepting a preferences path installs the catalog and
default layout before loading saved customization. Use a stable distinct
file for each persistent toolbar. Reusing a path or reserving a second
file for the same slot is rejected. A configured toolbar keeps its
projected catalog. Later registrations do not repopulate it.

`bindShortcuts(app::Shortcuts&)` installs the current catalog; rebind after
registering more actions. The router allows one live collection at a time.
During relative mouse input a modified shortcut that shares a key with a
plain action runs on key-down. Its key-up cannot trigger the plain action.
Other shortcuts normally run on key release. The managed binding dispatches at most one action
matching the active slot, honoring action availability and
`allowInTextInput`. The binding follows activation without re-registration.
Projected toolbars do not add independent shortcut handlers. Existing
standalone shortcut mappers continue to run independently. A copied
collection shares the immutable definitions and borrowed layouts, with
independent activation and shortcut binding state.

See [the Composer architecture example](../../architecture/workspaces.md)
and [Toolbar](Toolbar_and_StatusBar.md).
