# Workspace architecture in Composer

Composer uses one application, document, and viewport across **Scene**,
**Volume**, **Library** and **Simulation**. Scene edits the document, Volume edits a private
geometry draft, Library edits the active external catalog and Simulation plays an isolated snapshot. Each workspace
projects its own tools and actions over the shared engine, renderer, and camera.

| Owner | Responsibility |
| --- | --- |
| `bg2e::ui::Workspace` | Calculate panel geometry and draw the windows supplied by an application. |
| `bg2e::ui::WorkspaceCollection` | Register borrowed layouts and immutable actions, select the active slot and project its toolbar, menus and shortcuts. |
| `bg2e_composer::EditorUi` | Own the collection and workspace layouts. Coordinate focus and draw the active workspace. |
| `bg2e_composer::actions` | Define Composer actions by menu and register them in display order before configuring the workspace toolbars. |
| `bg2e_composer::workspaces` | Define Scene at `Workspace0`, Volume at `Workspace1`, Library at `Workspace2` and Simulation at `Workspace3`. Own action masks and per-workspace toolbar preference filenames. |
| `bg2e_composer::workspaces::scene` | Implement `SceneWorkspace`, inspectors, import UI, material editing and resource tools. |
| `bg2e_composer::workspaces::library` | Own the Library editor layout and coordinate access to the active catalog session shared with the Scene browser. |
| `bg2e_composer::workspaces::common` | Implement shared settings windows and the persistent snapping preferences consumed by Scene and Volume. |
| `bg2e_composer::workspaces::volume` | Implement draft history, operand handles, gesture classification, preview rendering and draft publication helpers. `AppDelegate` owns the session and coordinates document commands. |

The Composer namespaces above are application internals. Reusable SDK
applications should use the public [WorkspaceCollection API](../api/ui/WorkspaceCollection.md).

## Register and project actions

This example follows Composer's registration order. The example uses Scene and Volume. The application owns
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
`Volume.cpp`, `Simulation.cpp` and `Window.cpp` in menu order. Each file defines menu paths,
workspace masks and callbacks that delegate to the application or the owner
of the UI. **Window** is the final menu in all four workspaces and **About**
is its final entry.

Save, Save As, Undo, and Redo share definitions across Scene and Volume.
The workspace selector is available in Scene, Library and Simulation. Volume Apply and
Cancel are also the default Volume toolbar actions. `Shortcuts.cpp` registers
**Cancel Current Edit**, the Geometry Builder `Esc` action. The toolbars
persist to `composer-scene-tools.toolbar`, `composer-volume-tools.toolbar`,
`composer-library-tools.toolbar` and `composer-simulation-tools.toolbar`. Switching slots preserves these layouts.

## Shared catalog session

SDK Composer uses the session owned by [MainLoop](../api/app/MainLoop.md#application-mode-and-library-lifetime).
The project locator selects the catalog independently of the startup scene.
SDK mode omits catalog switching and rejects switching commands during
execution and history replay. It uses `composer-sdk-library-tools.toolbar`
for the Library toolbar. The editor publishes snapshots for loading jobs
and checks that the active document and snapshot still match before
publishing a captured prefab.

Standalone Composer opens `<documents>/bg2e Composer/libraries/default.json` at startup,
using `PlatformTools::documentsPath()` to resolve the base directory. On first
use, it creates an empty catalog with a sibling `default/` resource directory.
The catalog panel in each workspace displays the active catalog's full path
in its title bar.
Scene's browser and the Library editor use the same live catalog. The
editor persists changes through a single [LibraryEditSession](../api/db/Library.md#edit-session).
In standalone mode closing a custom catalog restores the default catalog. Supported catalog switches and
scene changes triggered by model insertion or material application use Scene
history. Confirmed catalog file edits publish independently of Scene history.

Switching between Scene and Library settles active interactions and preserves
the Scene undo and redo stacks. Each workspace owns a separate
`common::SceneInspectorPanel` with its own UI state. They share the document
and selection manager. Scene supplies the node editor. Library uses the
read-only tree and component inspector, and keeps viewport transforms disabled.
Library tree clicks and viewport picks apply selection outside history.
The catalog selection remains independent. Model and prefab export recheck
the unique selected node, document state and catalog at the renderer boundary.

## Coordinate transitions at the application boundary

1. A Scene create or edit command queues Volume entry against the current document
   generation. The transition checks that document commands and background
   writers are idle, settles active interactions and preserves both Scene
   history stacks through `WorkspaceHistory::Preserve`.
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

## Simulation transitions

`workspace.simulation` requests `SimulationSlot`. [SimulationLifecycle](../../apps/bg2e_composer/src/SimulationLifecycle.cpp) validates a candidate at a stopped boundary and installs its camera, scene and preview controls together. `simulation.stop` is the default toolbar action. Escape requests Scene unless an [interaction station](physics.md#ui-interaction-stations) consumes it to return control to the player. `simulation.releaseCursor` suspends an existing capture with Option+Escape on macOS or Alt+Escape elsewhere. Composer restores it on the next left viewport press unless another explicit request has superseded it. Both transitions preserve document history. See [snapshot and restoration](physics.md#snapshot-and-restoration) and the [action definition](../../apps/bg2e_composer/src/actions/Simulation.cpp).
