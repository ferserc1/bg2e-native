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
#include "../workspaces/common/WorkspaceSlots.hpp"

namespace bg2e_composer::actions {

void ActionRegistry::registerEdit()
{
    const auto weakDelegate = _editor._delegate;
    using MenuSeparator = bg2e::ui::Toolbar::MenuSeparator;

    _workspaces.registerActions({
        {
            .id = "edit.undo",
            .label = "Undo",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->undoEdit();
                }
            },
            .dynamicLabel = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner ? owner->historyActionLabel(false) : std::string("Undo");
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->historyActionAvailable(false);
            },
            .shortcut = {
                .key = bg2e::app::KeyEvent::KeyZ,
                .cmdOrCtrlModifier = true,
                .allowInTextInput = false
            },
            .path = "Edit",
            .workspaceMask = workspaces::SharedSlots
        },
        {
            .id = "edit.redo",
            .label = "Redo",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->redoEdit();
                }
            },
            .dynamicLabel = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner ? owner->historyActionLabel(true) : std::string("Redo");
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->historyActionAvailable(true);
            },
            .shortcut = {
                .shiftModifier = true,
                .key = bg2e::app::KeyEvent::KeyZ,
                .cmdOrCtrlModifier = true,
                .allowInTextInput = false
            },
            .path = "Edit",
            .workspaceMask = workspaces::SharedSlots
        },
        {
            .id = "edit.record-selection-history",
            .label = "Record selection in undo history",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->toggleSelectionHistory();
                }
            },
            .checked = [weakDelegate]
            {
                auto owner = weakDelegate.lock();
                return owner && owner->selectionHistoryEnabled();
            },
            .path = "Edit",
            .workspaceMask = workspaces::SceneSlot
        }
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "edit.duplicate",
            .label = "Duplicate",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->duplicateSelection();
                }
            },
            .shortcut = {.key = bg2e::app::KeyEvent::KeyD, .cmdOrCtrlModifier = true, .allowInTextInput = false},
            .path = "Edit",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "edit.remove",
            .label = "Remove",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->removeSelection();
                }
            },
            .shortcut = {.key = bg2e::app::KeyEvent::KeyBackspace, .allowInTextInput = false},
            .path = "Edit",
            .workspaceMask = workspaces::SceneSlot
        }
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "geometry.z-up-to-y-up",
            .label = "Z up to Y up",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->editGeometry(command::geometry::Operation::ZUpToYUp);
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->geometryEditAvailable();
            },
            .path = "Edit",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "geometry.center",
            .label = "Center Geometry",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->editGeometry(command::geometry::Operation::Center);
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->geometryEditAvailable();
            },
            .path = "Edit",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "geometry.put-on-floor",
            .label = "Put on Floor",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->editGeometry(command::geometry::Operation::PutOnFloor);
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->geometryEditAvailable();
            },
            .path = "Edit",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "geometry.centimeters-to-meters",
            .label = "centimeters to meters",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->editGeometry(command::geometry::Operation::CentimetersToMeters);
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->geometryEditAvailable();
            },
            .path = "Edit",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "geometry.meters-to-centimeters",
            .label = "meters to centimeters",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->editGeometry(command::geometry::Operation::MetersToCentimeters);
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->geometryEditAvailable();
            },
            .path = "Edit",
            .workspaceMask = workspaces::SceneSlot
        }
    });

    using bg2e::app::KeyEvent;
    using bg2e::manipulation::TransformGizmoMode;
    using workspaces::volume::HandleMode;
    const auto transformAction = [weakDelegate](const char* id, const char* label, KeyEvent::Key key, auto mode,
        auto available, auto current, auto select, bg2e::ui::WorkspaceMask workspace)
    {
        return bg2e::ui::ActionDefinition{
            .id = id,
            .label = label,
            .execute = [weakDelegate, key, mode, select]
            {
                if (const auto owner = weakDelegate.lock(); owner && owner->acceptTransformAction(key))
                {
                    ((*owner).*select)(mode);
                }
            },
            .enabled = [weakDelegate, available]
            {
                const auto owner = weakDelegate.lock();
                return owner && ((*owner).*available)();
            },
            .checked = [weakDelegate, mode, current]
            {
                const auto owner = weakDelegate.lock();
                return owner && ((*owner).*current)() == mode;
            },
            .shortcut = {.key = key, .allowInTextInput = false},
            .path = "Edit|Transform",
            .workspaceMask = workspace
        };
    };
    const auto sceneTool = [&](const char* id, const char* label, KeyEvent::Key key, TransformGizmoMode mode)
    {
        return transformAction(id, label, key, mode, &AppDelegate::sceneTransformModeAvailable,
            &AppDelegate::sceneTransformMode, &AppDelegate::setSceneTransformMode, workspaces::SceneSlot);
    };
    const auto volumeTool = [&](const char* id, const char* label, KeyEvent::Key key, HandleMode mode)
    {
        return transformAction(id, label, key, mode, &AppDelegate::volumeHandleModeAvailable,
            &AppDelegate::volumeHandleMode, &AppDelegate::requestVolumeHandleMode, workspaces::GeometryBuilderSlot);
    };
    // These keys are routed in AppDelegate before Workspace shortcuts run.
    // In particular, Space reserves W/E for camera navigation for that press.
    _workspaces.registerActions({
        sceneTool("edit.transform.translate", "Translate", KeyEvent::KeyW, TransformGizmoMode::Translate),
        sceneTool("edit.transform.rotate", "Rotate", KeyEvent::KeyE, TransformGizmoMode::Rotate),
        sceneTool("edit.transform.scale", "Scale", KeyEvent::KeyR, TransformGizmoMode::Scale),
        sceneTool("edit.transform.all", "Transform", KeyEvent::KeyT, TransformGizmoMode::Transform),
        volumeTool("volume.transform.translate", "Translate", KeyEvent::KeyW, HandleMode::Translate),
        volumeTool("volume.transform.rotate", "Rotate", KeyEvent::KeyE, HandleMode::Rotate),
        volumeTool("volume.transform.dimensions", "Dimensions", KeyEvent::KeyR, HandleMode::Dimensions)
    });

    const auto weakEditor = _editor.weak_from_this();
    const auto primitiveEditAvailable = [weakDelegate]
    {
        const auto delegate = weakDelegate.lock();
        return delegate && delegate->volumePrimitiveEditAvailable();
    };
    _workspaces.registerActions({
        {
            .id = "volume.duplicate-primitive",
            .label = "Duplicate Primitive",
            .execute = [weakEditor]
            {
                if (const auto ui = weakEditor.lock())
                {
                    ui->editVolumePrimitive(true);
                }
            },
            .enabled = primitiveEditAvailable,
            .shortcut = {.key = bg2e::app::KeyEvent::KeyD, .cmdOrCtrlModifier = true, .allowInTextInput = false},
            .path = "Edit",
            .workspaceMask = workspaces::GeometryBuilderSlot
        },
        {
            .id = "volume.remove-primitive",
            .label = "Remove Primitive",
            .execute = [weakEditor]
            {
                if (const auto ui = weakEditor.lock())
                {
                    ui->editVolumePrimitive(false);
                }
            },
            .enabled = primitiveEditAvailable,
            .shortcut = {.key = bg2e::app::KeyEvent::KeyBackspace, .allowInTextInput = false},
            .path = "Edit",
            .workspaceMask = workspaces::GeometryBuilderSlot
        }
    });
}

}
