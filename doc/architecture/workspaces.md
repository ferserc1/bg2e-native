# Workspace architecture in Composer

Composer uses one application, document and viewport across **Scene** and
**Volume**. Switching workspaces changes the tools, action availability and
history context. The same engine, renderer and camera serve both.

| Owner | Responsibility |
| --- | --- |
| `bg2e::ui::Workspace` | Calculate panel geometry and draw the windows supplied by an application. |
| `bg2e::ui::WorkspaceCollection` | Register borrowed layouts and immutable actions, select the active slot and project its toolbar, menus and shortcuts. |
| `bg2e_composer::EditorUi` | Own the collection and Volume layout. Coordinate focus and draw the active workspace. |
| `bg2e_composer::actions` | Define Composer actions by menu and register them in display order before either toolbar is configured. |
| `bg2e_composer::workspaces` | Define Scene at `Workspace0`, Volume at `Workspace1`, their shared mask and distinct toolbar preference filenames. |
| `bg2e_composer::workspaces::scene` | Implement `SceneWorkspace`, inspectors, import UI, material editing and resource tools. |
| `bg2e_composer::workspaces::common` | Implement shared settings windows and the persistent snapping preferences consumed by Scene and Volume. |
| `bg2e_composer::workspaces::volume` | Implement draft history, operand handles, gesture classification, preview rendering and draft publication helpers. `AppDelegate` owns the session and coordinates document commands. |

The Composer namespaces above are application internals. Reusable SDK
applications should use the public [WorkspaceCollection API](../api/ui/WorkspaceCollection.md).

## Register and project actions

This example follows Composer's registration order. The application owns
the workspace and toolbar objects, callbacks, and event router. Call it
once during initialization with fresh toolbars and stable settings paths.

```cpp
#include <bg2e/ui/Workspace.hpp>

void configureEditor(bg2e::ui::WorkspaceCollection& workspaces,
    bg2e::ui::Workspace& scene, bg2e::ui::Workspace& volume,
    bg2e::ui::Toolbar& sceneToolbar, bg2e::ui::Toolbar& volumeToolbar,
    bg2e::app::Shortcuts& shortcuts, const std::filesystem::path& settings,
    std::function<void()> save, std::function<void()> apply)
{
    using namespace bg2e::ui;

    workspaces.registerWorkspace(Workspace0, scene);
    workspaces.registerWorkspace(Workspace1, volume);
    workspaces.registerActions({
        {
            .id = "file.save", .label = "Save", .execute = save,
            .shortcut = {.key = bg2e::app::KeyEvent::KeyS, .cmdOrCtrlModifier = true},
            .path = "File", .workspaceMask = Workspace0 | Workspace1
        },
        {
            .id = "volume.apply", .label = "Apply", .execute = apply,
            .path = "Volume", .workspaceMask = Workspace1
        }
    });

    workspaces.configureToolbar(Workspace0, sceneToolbar, {{}, {"file.save"}},
        settings / "scene.toolbar");
    workspaces.configureToolbar(Workspace1, volumeToolbar, {{}, {"volume.apply"}},
        settings / "volume.toolbar");
    workspaces.activate(Workspace0);
    workspaces.bindShortcuts(shortcuts);
}
```

Composer's [action registry](../../apps/bg2e_composer/src/actions/ActionRegistry.cpp)
calls the definitions in `File.cpp`, `Edit.cpp`, `View.cpp`, `CreateNode.cpp`,
`Volume.cpp`, and `Window.cpp` in menu order. Each file defines menu paths,
workspace masks and callbacks that delegate to the application or the owner
of the UI. **Window** is the final menu in both workspaces and **About**
is its final entry.

Save, Save As, Undo, Redo and shared settings use one definition each across
both slots. Volume Apply and Cancel are also the default Volume toolbar
actions. `Shortcuts.cpp` registers **Cancel Current Edit**, the Geometry
Builder `Esc` action. It is the only action without a menu entry.
The toolbars persist to
`composer-scene-tools.toolbar` and `composer-volume-tools.toolbar`. Switching
slots does not rewrite those layouts.

## Coordinate transitions at the application boundary

1. A Scene create or edit command queues entry against the current document
   generation. The transition checks that document commands and background
   writers are idle, settles active interactions and clears incompatible
   workspace history at the transition boundary.
2. Volume captures the owner, drawable revision, selection and orbit state.
   A new builder's node remains detached during drafting. Existing output
   stays in the scene while the editor substitutes a transient preview for
   the owner in the viewport. Draft edits have their own undo and redo.
3. The active-slot callback switches the layout and releases stale UI focus.
   A workspace input epoch prevents buffered input from the old layout
   from acting on the new one.
4. Apply settles the draft and publishes it before returning to Scene.
   Cancel discards the draft and restores the Scene interaction state.
   Save and Save As can publish and continue in Volume with a fresh draft
   history. Failures keep the draft available for correction or retry.

`WorkspaceCollection::activate` changes UI routing. The application
coordinates document, camera, resources and history through
`WorkspaceTransitions.cpp`, `VolumeSession.cpp` and `DocumentIo.cpp`.
The [geometry builder architecture](geometry_builder.md) describes the
publication boundary and the [Composer guide](../apps/composer/volume.md)
covers the corresponding controls.
