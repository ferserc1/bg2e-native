/*
 *    business grade graphic engine (bg2 engine)
 *    Copyright (C) 2026  Fernando Serrano Carpena
 *
 *    This program is free software: you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, either version 3 of the License, or
 *    (at your option) any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "ActionRegistry.hpp"
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/scene/Scene.hpp>
#include "../command/library/OpenLibrary.hpp"
#include "../EditorUi.hpp"
#include "../AppDelegate.hpp"
#include "../workspaces/scene/SceneWorkspace.hpp"
#include "../workspaces/common/WorkspaceSlots.hpp"
#include "../workspaces/library/LibraryWorkspace.hpp"

namespace bg2e_composer::actions {

void ActionRegistry::registerFile()
{
    const auto weakDelegate = _editor._delegate;
    const auto weakScene = _editor._scene->weak_from_this();
    const auto weakLibrary = _editor._library->weak_from_this();
    using MenuSeparator = bg2e::ui::Toolbar::MenuSeparator;

    _workspaces.registerActions({
        {
            .id = "file.open",
            .menuLabel = "Open...",
            .toolLabel = "Open Scene",
            .tooltip = "Choose a scene file to open in Composer.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->openDocument();
                }
            },
            .shortcut = {.ctrlModifier = true, .key = bg2e::app::KeyEvent::KeyO},
            .path = "File",
            .workspaceMask = workspaces::SceneSlot
        }
    });

    if (const auto* loop = bg2e::app::MainLoop::current();
        loop && loop->mode() == bg2e::app::ApplicationMode::SdkComposer)
    {
        _workspaces.registerDynamicSubmenu("File", "Open Project Scene", workspaces::SceneSlot, [weakDelegate]
        {
            std::vector<bg2e::ui::DynamicMenuEntry> entries;
            const auto directory = bg2e::app::MainLoop::current()->sdkScenePath();
            for (const auto& name : bg2e::scene::Scene::projectScenes())
            {
                const auto folder = directory / std::u8string(name.begin(), name.end());
                entries.push_back({name, [weakDelegate, folder]
                {
                    if (const auto owner = weakDelegate.lock())
                    {
                        owner->openDocument(folder);
                    }
                }});
            }
            if (entries.empty())
            {
                entries.push_back({"No project scenes", {}});
            }
            return entries;
        });
    }

    _workspaces.registerActions({
        {
            .id = "file.new",
            .menuLabel = "New Scene",
            .toolLabel = "New Scene",
            .tooltip = "Start a new empty scene.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->newDocument();
                }
            },
            .shortcut = {.ctrlModifier = true, .key = bg2e::app::KeyEvent::KeyN},
            .path = "File",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "file.close",
            .menuLabel = "Close Scene",
            .toolLabel = "Close Scene",
            .tooltip = "Close the current scene and return to an empty document.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->newDocument();
                }
            },
            .path = "File",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "file.import",
            .menuLabel = "Import Model or Prefab...",
            .toolLabel = "Import Model or Prefab",
            .tooltip = "Choose a model or legacy scene file to add to the current scene.",
            .execute = [weakScene]
            {
                if (auto ui = weakScene.lock())
                {
                    if (auto owner = ui->_delegate.lock())
                    {
                        ui->chooseImport(owner);
                    }
                }
            },
            .path = "File",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "file.import-prefab",
            .menuLabel = "Import Portable Prefab...",
            .toolLabel = "Import Portable Prefab",
            .tooltip = "Choose a prefab folder to insert under the selected node or scene root.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->importPortablePrefab();
                }
            },
            .path = "File",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "file.export-selection",
            .menuLabel = "Export Selection...",
            .toolLabel = "Export Selected Models",
            .tooltip = "Export the selected models to files.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->exportSelectedModels();
                }
            },
            .path = "File",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "file.export-prefab",
            .menuLabel = "Export Prefab...",
            .toolLabel = "Export Prefab",
            .tooltip = "Save one selected subtree and its resources as a portable prefab.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->exportPortablePrefab();
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                const auto selection = owner ? owner->selection() : nullptr;
                return selection && selection->selectedNodes().size() == 1 && selection->selectedNode();
            },
            .path = "File",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "file.save",
            .menuLabel = "Save",
            .toolLabel = "Save Scene",
            .tooltip = "Save the current scene to disk.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->saveDocument();
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && (!owner->volumeSessionActive() || owner->volumePublicationAvailable());
            },
            .shortcut = {.ctrlModifier = true, .key = bg2e::app::KeyEvent::KeyS},
            .path = "File",
            .workspaceMask = workspaces::SharedSlots
        },
        {
            .id = "file.save-as",
            .menuLabel = "Save As...",
            .toolLabel = "Save Scene As",
            .tooltip = "Choose a new file path for the current scene.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->saveDocument(true);
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && (!owner->volumeSessionActive() || owner->volumePublicationAvailable());
            },
            .shortcut = {.ctrlModifier = true, .shiftModifier = true, .key = bg2e::app::KeyEvent::KeyS},
            .path = "File",
            .workspaceMask = workspaces::SharedSlots
        }
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "volume.close-scene",
            .menuLabel = "Close Scene",
            .toolLabel = "Close Scene",
            .tooltip = "Leave the geometry builder and close the current scene.",
            .execute = [weakDelegate]
            {
                if (const auto delegate = weakDelegate.lock())
                {
                    delegate->newDocument();
                }
            },
            .path = "File",
            .workspaceMask = workspaces::GeometryBuilderSlot
        }
    }, MenuSeparator::AfterAction);

    if (command::library::LibraryBrowserState::canSwitch())
    {
        _workspaces.registerActions({
            {
                .id = "library.open",
                .menuLabel = "Open Library...",
                .toolLabel = "Open Library",
                .tooltip = "Choose a library file to browse and edit.",
                .execute = [weakLibrary]
                {
                    if (const auto library = weakLibrary.lock())
                    {
                        library->chooseLibrary();
                    }
                },
                .enabled = [weakLibrary]
                {
                    const auto library = weakLibrary.lock();
                    return library && library->available();
                },
                .shortcut = {.ctrlModifier = true, .key = bg2e::app::KeyEvent::KeyO},
                .path = "File",
                .workspaceMask = workspaces::LibrarySlot
            },
            {
                .id = "library.close",
                .menuLabel = "Close Library",
                .toolLabel = "Close Library",
                .tooltip = "Close the current library and clear its catalog from the workspace.",
                .execute = [weakLibrary]
                {
                    if (const auto library = weakLibrary.lock())
                    {
                        library->closeLibrary();
                    }
                },
                .enabled = [weakLibrary]
                {
                    const auto library = weakLibrary.lock();
                    return library && library->canCloseLibrary();
                },
                .path = "File",
                .workspaceMask = workspaces::LibrarySlot
            }
        }, MenuSeparator::AfterAction);
    }

    _workspaces.registerActions({
        {
            .id = "file.quit",
            .menuLabel = "Quit",
            .toolLabel = "Quit Composer",
            .tooltip = "Close Composer, with a prompt if the scene has unsaved changes.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->requestQuit();
                }
            },
            .shortcut = {.ctrlModifier = true, .key = bg2e::app::KeyEvent::KeyQ},
            .path = "File",
            .workspaceMask = workspaces::AllSlots
        }
    });
}

}
