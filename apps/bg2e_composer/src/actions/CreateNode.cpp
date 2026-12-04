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

void ActionRegistry::registerCreateNode()
{
    const auto weakDelegate = _editor._delegate;
    using MenuSeparator = bg2e::ui::Toolbar::MenuSeparator;

    _workspaces.registerActions({
        {
            .id = "create.volume",
            .label = "Create Volume",
            .execute = [weakDelegate]
            {
                if (const auto owner = weakDelegate.lock())
                {
                    owner->beginNewVolume();
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->volumeEntryAvailable();
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.group",
            .label = "Group",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(0);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.camera",
            .label = "Camera",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(1);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.light",
            .label = "Light",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(2);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.environment",
            .label = "Environment",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(3);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.text",
            .label = "Text",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(4);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        }
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "create.cube",
            .label = "Create Cube",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addPrimitive(0);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.sphere",
            .label = "Create Sphere",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addPrimitive(1);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.plane",
            .label = "Create Plane",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addPrimitive(2);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.cone",
            .label = "Create Cone",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addPrimitive(3);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.cylinder",
            .label = "Create Cylinder",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addPrimitive(4);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        }
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "create.instance-from-owner",
            .label = "Instance from selected owner",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->createDrawableInstanceFromOwner();
                }
            },
            .enabled = [weakDelegate]
            {
                const auto owner = weakDelegate.lock();
                return owner && owner->canCreateDrawableInstanceFromOwner();
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        }
    });
}

}
