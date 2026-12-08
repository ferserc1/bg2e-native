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
            .label = "Open...",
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
        },
        {
            .id = "file.new",
            .label = "New Scene",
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
            .label = "Close Scene",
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
            .label = "Import Model or Prefab...",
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
            .id = "file.export-selection",
            .label = "Export Selected Model(s)...",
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
            .id = "file.save",
            .label = "Save",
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
            .label = "Save as...",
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
            .label = "Close Scene",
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

    _workspaces.registerActions({
        {
            .id = "library.open",
            .label = "Open Library...",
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
            .label = "Close Library",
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

    _workspaces.registerActions({
        {
            .id = "file.quit",
            .label = "Quit",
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
