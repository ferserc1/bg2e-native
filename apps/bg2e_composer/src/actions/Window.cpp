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
#include "../workspaces/common/SettingsWindows.hpp"
#include "../workspaces/common/WorkspaceSlots.hpp"
#include "../workspaces/library/LibraryWorkspace.hpp"

#include <bg2e/base/PlatformTools.hpp>

namespace bg2e_composer::actions {

void ActionRegistry::registerWindow()
{
    const auto weakScene = _editor._scene->weak_from_this();
    const std::weak_ptr<workspaces::common::SettingsWindows> weakSettings = _editor._settings;
    const auto weakEditor = _editor.weak_from_this();
    const auto weakLibrary = _editor._library->weak_from_this();
    using MenuSeparator = bg2e::ui::Toolbar::MenuSeparator;
    const auto assets = bg2e::base::PlatformTools::assetPath();

    const auto workspaceAction = [weakEditor](const char* id, const char* label, bg2e::ui::WorkspaceMask slot)
    {
        return bg2e::ui::ActionDefinition{
            .id = id,
            .label = label,
            .execute = [weakEditor, slot]
            {
                if (const auto ui = weakEditor.lock())
                {
                    ui->requestWorkspace(slot);
                }
            },
            .checked = [weakEditor, slot]
            {
                const auto ui = weakEditor.lock();
                return ui && ui->_workspaces.activeSlot() == slot;
            },
            .path = "Window|Workspace",
            .workspaceMask = workspaces::CatalogSlots
        };
    };
    _workspaces.registerActions({
        workspaceAction("workspace.scene", "Scene", workspaces::SceneSlot),
        workspaceAction("workspace.library", "Library", workspaces::LibrarySlot)
    }, MenuSeparator::AfterSubmenu);

    _workspaces.registerActions({
        {
            .id = "panel.model-properties",
            .label = "Model Properties",
            .iconPath = assets / "material-editor-icon.png",
            .execute = [weakScene]
            {
                if (auto owner = weakScene.lock())
                {
                    owner->_workspace.toggleLeftPanel();
                }
            },
            .checked = [weakScene]
            {
                auto owner = weakScene.lock();
                return owner && owner->_workspace.leftPanelVisible();
            },
            .path = "Window",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "panel.scene",
            .label = "Scene",
            .iconPath = assets / "scene-editor-icon.png",
            .execute = [weakScene]
            {
                if (auto owner = weakScene.lock())
                {
                    owner->_workspace.toggleRightPanel();
                }
            },
            .checked = [weakScene]
            {
                auto owner = weakScene.lock();
                return owner && owner->_workspace.rightPanelVisible();
            },
            .path = "Window",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "panel.library",
            .label = "Library Panel",
            .execute = [weakScene]
            {
                if (const auto scene = weakScene.lock())
                {
                    scene->toggleLibraryPanel();
                }
            },
            .checked = [weakScene]
            {
                const auto scene = weakScene.lock();
                return scene && scene->_workspace.bottomPanelVisible();
            },
            .path = "Window",
            .workspaceMask = workspaces::SceneSlot
        }
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "window.ui-settings",
            .label = "User Interface",
            .execute = [weakSettings]
            {
                if (auto settings = weakSettings.lock())
                {
                    settings->openInterface();
                }
            },
            .path = "Window|Settings",
            .workspaceMask = workspaces::AllSlots
        },
        {
            .id = "window.graphics-settings",
            .label = "Graphics",
            .execute = [weakSettings]
            {
                if (auto settings = weakSettings.lock())
                {
                    settings->graphics().open();
                }
            },
            .path = "Window|Settings",
            .workspaceMask = workspaces::SharedSlots
        }
    });

    _workspaces.registerActions({
        {
            .id = "window.debug",
            .label = "Debug",
            .execute = [weakScene]
            {
                if (auto owner = weakScene.lock())
                {
                    owner->_debugWindow.open();
                }
            },
            .checked = [weakScene]
            {
                const auto owner = weakScene.lock();
                return owner && owner->_debugWindow.isOpen();
            },
            .path = "Window|Developer",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "window.performance",
            .label = "Performance",
            .execute = [weakScene]
            {
                if (auto owner = weakScene.lock())
                {
                    owner->_performance.open();
                }
            },
            .checked = [weakScene]
            {
                const auto owner = weakScene.lock();
                return owner && owner->_performance.isOpen();
            },
            .path = "Window|Developer",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "window.import-settings",
            .label = "Import Settings",
            .execute = [weakScene]
            {
                if (auto owner = weakScene.lock())
                {
                    owner->_importSettingsWindow.open();
                }
            },
            .path = "Window|Developer",
            .workspaceMask = workspaces::SceneSlot
        }
    }, MenuSeparator::AfterSubmenu);

    _workspaces.registerActions({
        {
            .id = "window.lightmap-baker",
            .label = "UV and Lightmap Baker...",
            .execute = [weakScene]
            {
                if (auto owner = weakScene.lock())
                {
                    owner->_lightmap.open();
                }
            },
            .path = "Window",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "window.scene-resources",
            .label = "Scene Resources Manager",
            .execute = [weakScene]
            {
                if (auto owner = weakScene.lock())
                {
                    owner->_sceneResources.open();
                }
            },
            .path = "Window",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "window.drawable-instances",
            .label = "Drawable Instances",
            .execute = [weakScene]
            {
                if (auto owner = weakScene.lock())
                {
                    owner->_drawableInstances.open();
                }
            },
            .checked = [weakScene]
            {
                const auto owner = weakScene.lock();
                return owner && owner->_drawableInstances.isOpen();
            },
            .path = "Window",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "library.resources",
            .label = "Library Resources Manager",
            .execute = [weakLibrary]
            {
                if (const auto library = weakLibrary.lock())
                {
                    library->openResources();
                }
            },
            .enabled = [weakLibrary]
            {
                const auto library = weakLibrary.lock();
                return library && library->libraryOpen() && library->available();
            },
            .path = "Window",
            .workspaceMask = workspaces::LibrarySlot
        }
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "window.about",
            .label = "About",
            .execute = [weakEditor]
            {
                if (const auto ui = weakEditor.lock())
                {
                    ui->_about.open();
                }
            },
            .path = "Window",
            .workspaceMask = bg2e::ui::WorkspaceAll
        }
    });
}

}
