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
            .menuLabel = "Undo",
            .toolLabel = "Undo",
            .tooltip = "Reverse the most recent action in the undo history.",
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
            .menuLabel = "Redo",
            .toolLabel = "Redo",
            .tooltip = "Restore the most recently undone action.",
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
            .menuLabel = "Record Selection in History",
            .toolLabel = "Record Selection History",
            .tooltip = "Include selection changes in the undo and redo history.",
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
            .menuLabel = "Duplicate",
            .toolLabel = "Duplicate Selection",
            .tooltip = "Make a copy of the selected scene objects.",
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
            .menuLabel = "Remove",
            .toolLabel = "Remove Selection",
            .tooltip = "Remove the selected objects from the scene.",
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
            .menuLabel = "Z Up to Y Up",
            .toolLabel = "Convert Z Up to Y Up",
            .tooltip = "Convert the selected geometry from a Z-up to a Y-up coordinate system.",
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
            .menuLabel = "Center Geometry",
            .toolLabel = "Center Geometry",
            .tooltip = "Move the selected geometry so its bounds are centered around its origin.",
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
            .menuLabel = "Put on Floor",
            .toolLabel = "Put Geometry on Floor",
            .tooltip = "Move the selected geometry vertically so its lowest point rests on the floor.",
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
            .menuLabel = "Centimeters to Meters",
            .toolLabel = "Convert cm to m",
            .tooltip = "Convert the selected geometry from centimeters to meters.",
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
            .menuLabel = "Meters to Centimeters",
            .toolLabel = "Convert m to cm",
            .tooltip = "Convert the selected geometry from meters to centimeters.",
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
    const auto transformAction = [weakDelegate](const char* id, const char* menuLabel, const char* toolLabel,
        const char* tooltip, KeyEvent::Key key, auto mode,
        auto available, auto current, auto select, bg2e::ui::WorkspaceMask workspace)
    {
        return bg2e::ui::ActionDefinition{
            .id = id,
            .menuLabel = menuLabel,
            .toolLabel = toolLabel,
            .tooltip = tooltip,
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
    const auto sceneTool = [&](const char* id, const char* menuLabel, const char* toolLabel,
        const char* tooltip, KeyEvent::Key key, AppDelegate::SceneTransformMode mode)
    {
        return transformAction(id, menuLabel, toolLabel, tooltip, key, mode, &AppDelegate::sceneTransformModeAvailable,
            &AppDelegate::sceneTransformMode, &AppDelegate::setSceneTransformMode, workspaces::SceneSlot);
    };
    const auto volumeTool = [&](const char* id, const char* menuLabel, const char* toolLabel,
        const char* tooltip, KeyEvent::Key key, HandleMode mode)
    {
        return transformAction(id, menuLabel, toolLabel, tooltip, key, mode, &AppDelegate::volumeHandleModeAvailable,
            &AppDelegate::volumeHandleMode, &AppDelegate::requestVolumeHandleMode, workspaces::GeometryBuilderSlot);
    };
    // These keys are routed in AppDelegate before Workspace shortcuts run.
    // Space reserves Q/W/E for camera navigation in the scene for that press.
    _workspaces.registerActions({
        sceneTool("edit.transform.translate", "Translate", "Move Selection",
            "Use the translation gizmo to move the selected scene objects.", KeyEvent::KeyW, TransformGizmoMode::Translate),
        sceneTool("edit.transform.rotate", "Rotate", "Rotate Selection",
            "Use the rotation gizmo to rotate the selected scene objects.", KeyEvent::KeyE, TransformGizmoMode::Rotate),
        sceneTool("edit.transform.scale", "Scale", "Scale Selection",
            "Use the scale gizmo to resize the selected scene objects.", KeyEvent::KeyR, TransformGizmoMode::Scale),
        sceneTool("edit.transform.all", "All Handles", "Transform Selection",
            "Show translation, rotation, and scale handles for the selection.", KeyEvent::KeyT, TransformGizmoMode::Transform),
        sceneTool("edit.transform.hidden", "Hidden", "Hide Transform Gizmo",
            "Hide the transform gizmo while keeping the selection.", KeyEvent::KeyQ, std::nullopt),
        volumeTool("volume.transform.translate", "Translate", "Move Primitive",
            "Use the translation handles to move the selected primitive.", KeyEvent::KeyW, HandleMode::Translate),
        volumeTool("volume.transform.rotate", "Rotate", "Rotate Primitive",
            "Use the rotation handles to rotate the selected primitive.", KeyEvent::KeyE, HandleMode::Rotate),
        volumeTool("volume.transform.dimensions", "Dimensions", "Resize Primitive",
            "Use the dimension handles to resize the selected primitive.", KeyEvent::KeyR, HandleMode::Dimensions)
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
            .menuLabel = "Duplicate Primitive",
            .toolLabel = "Duplicate Primitive",
            .tooltip = "Copy the selected primitive in the geometry builder.",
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
            .menuLabel = "Remove Primitive",
            .toolLabel = "Remove Primitive",
            .tooltip = "Remove the selected primitive from the volume draft.",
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
