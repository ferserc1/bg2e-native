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
#include <bg2e/app/MainLoop.hpp>

namespace bg2e_composer::actions {

void ActionRegistry::registerWindow()
{
    const auto weakScene = _editor._scene->weak_from_this();
    const std::weak_ptr<workspaces::common::SettingsWindows> weakSettings = _editor._settings;
    const auto weakEditor = _editor.weak_from_this();
    const auto weakLibrary = _editor._library->weak_from_this();
    using MenuSeparator = bg2e::ui::Toolbar::MenuSeparator;
    const auto assets = bg2e::base::PlatformTools::assetPath();

    const auto workspaceAction = [weakEditor](const char* id, const char* menuLabel, const char* toolLabel,
        const char* tooltip, bg2e::ui::WorkspaceMask slot)
    {
        return bg2e::ui::ActionDefinition{
            .id = id,
            .menuLabel = menuLabel,
            .toolLabel = toolLabel,
            .tooltip = tooltip,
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
            .workspaceMask = workspaces::CatalogSlots | workspaces::SimulationSlot
        };
    };
    _workspaces.registerActions({
        workspaceAction("workspace.scene", "Scene", "Switch to Scene",
            "Switch to the workspace for editing and rendering scenes.", workspaces::SceneSlot),
        workspaceAction("workspace.library", "Library", "Switch to Library",
            "Switch to the workspace for browsing and editing asset libraries.", workspaces::LibrarySlot),
        workspaceAction("workspace.simulation", "Simulation", "Switch to Simulation",
            "Run an isolated preview of the current scene.", workspaces::SimulationSlot)
    }, MenuSeparator::AfterSubmenu);

    _workspaces.registerActions({
        {
            .id = "panel.model-properties",
            .menuLabel = "Model Properties",
            .toolLabel = "Model Properties Panel",
            .iconPath = assets / "material-editor-icon.png",
            .tooltip = "Show or hide the panel for editing model properties.",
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
            .menuLabel = "Scene Panel",
            .toolLabel = "Scene Panel",
            .iconPath = assets / "scene-editor-icon.png",
            .tooltip = "Show or hide the panel with the scene hierarchy.",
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
            .menuLabel = "Library Panel",
            .toolLabel = "Library Panel",
            .iconPath = assets / "icons" / "composer" / "library-panel.png",
            .tooltip = "Show or hide the library browser in the Scene workspace.",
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
            .menuLabel = "User Interface",
            .toolLabel = "Interface Settings",
            .tooltip = "Open the settings for the Composer interface.",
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
            .menuLabel = "Graphics",
            .toolLabel = "Graphics Settings",
            .tooltip = "Open the graphics and rendering settings.",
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
            .menuLabel = "Debug",
            .toolLabel = "Debug Window",
            .tooltip = "Open the Composer debug window.",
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
            .menuLabel = "Performance",
            .toolLabel = "Performance Monitor",
            .tooltip = "Open the window for inspecting performance measurements.",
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
            .menuLabel = "Import Settings",
            .toolLabel = "Import Settings",
            .tooltip = "Open the model import options.",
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

    if (const auto* loop = bg2e::app::MainLoop::current();
        loop && loop->mode() == bg2e::app::ApplicationMode::SdkComposer)
    {
        _workspaces.registerActions({
            {
                .id = "window.project-settings",
                .menuLabel = "Project Settings",
                .toolLabel = "Project Settings",
                .tooltip = "Choose startup scenes and create project scenes.",
                .execute = [weakScene]
                {
                    if (auto owner = weakScene.lock())
                    {
                        owner->_projectSettings.open();
                    }
                },
                .path = "Window",
                .workspaceMask = workspaces::SceneSlot
            }
        });
    }

    _workspaces.registerActions({
        {
            .id = "window.lightmap-baker",
            .menuLabel = "UV and Lightmap Baker...",
            .toolLabel = "UV and Lightmap Baker",
            .tooltip = "Open the tools for generating lightmap UVs and baking lighting.",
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
            .menuLabel = "Scene Resources",
            .toolLabel = "Scene Resources Manager",
            .tooltip = "Inspect and manage resources referenced by the current scene.",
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
            .menuLabel = "Drawable Instances",
            .toolLabel = "Drawable Instances",
            .tooltip = "Inspect and manage Drawable instances and their owners in the scene.",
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
            .menuLabel = "Library Resources",
            .toolLabel = "Library Resources Manager",
            .tooltip = "Inspect and manage files referenced by the current library.",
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
            .menuLabel = "About",
            .toolLabel = "About Composer",
            .tooltip = "Show version and project information for Composer.",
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
