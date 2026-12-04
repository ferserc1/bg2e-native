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

#include <utility>

namespace bg2e_composer::actions {

void ActionRegistry::registerView()
{
    const auto weakDelegate = _editor._delegate;
    const auto weakScene = _editor._scene->weak_from_this();

    _workspaces.registerActions({
        {
            .id = "view.reset-camera",
            .label = "Reset camera",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->resetCamera();
                }
            },
            .path = "View",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "view.frame-selection",
            .label = "Frame selection",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->frameSelection();
                }
            },
            .path = "View",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "view.analyze-best-view",
            .label = "Analyze best view",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->analyzeBestView();
                }
            },
            .shortcut = {.ctrlModifier = true, .key = bg2e::app::KeyEvent::KeyF},
            .path = "View",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "view.toggle-selection-highlight",
            .label = "Toggle selection highlight",
            .execute = [weakScene]
            {
                if (auto owner = weakScene.lock())
                {
                    owner->cycleSelectionHighlight();
                }
            },
            .shortcut = {.shiftModifier = true, .key = bg2e::app::KeyEvent::KeySpace},
            .path = "View",
            .workspaceMask = workspaces::SceneSlot
        }
    });

    using VolumeViewAction = AppDelegate::VolumeViewAction;
    const auto volumeViewAction = [weakDelegate](const char* id, const char* label, VolumeViewAction action,
        bg2e::app::Shortcuts::ShortcutData shortcut = {})
    {
        return bg2e::ui::ActionDefinition{
            .id = id,
            .label = label,
            .execute = [weakDelegate, action]
            {
                if (const auto owner = weakDelegate.lock())
                {
                    owner->changeVolumeView(action);
                }
            },
            .enabled = [weakDelegate, action]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->volumeViewAvailable(action);
            },
            .shortcut = std::move(shortcut),
            .path = "View",
            .workspaceMask = workspaces::GeometryBuilderSlot
        };
    };
    _workspaces.registerActions({
        volumeViewAction("volume.reset-camera", "Reset camera", VolumeViewAction::Reset),
        volumeViewAction("volume.frame-selection", "Frame selection", VolumeViewAction::FrameSelection),
        volumeViewAction("volume.analyze-best-view", "Analyze best view", VolumeViewAction::AnalyzeBestView,
            {.ctrlModifier = true, .key = bg2e::app::KeyEvent::KeyF, .allowInTextInput = false})
    });
}

}
