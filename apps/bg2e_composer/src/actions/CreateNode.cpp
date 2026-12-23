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

#include <bg2e/base/PlatformTools.hpp>

namespace bg2e_composer::actions {

void ActionRegistry::registerCreateNode()
{
    const auto weakDelegate = _editor._delegate;
    const auto icons = bg2e::base::PlatformTools::assetPath() / "icons" / "composer";
    using MenuSeparator = bg2e::ui::Toolbar::MenuSeparator;

    _workspaces.registerActions({
        {
            .id = "create.volume",
            .menuLabel = "Volume",
            .toolLabel = "Create Volume",
            .iconPath = icons / "create-volume.png",
            .tooltip = "Open the geometry builder to create a volume from primitives.",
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
            .menuLabel = "Group",
            .toolLabel = "Create Group",
            .iconPath = icons / "create-group.png",
            .tooltip = "Add an empty node for grouping and organizing scene objects.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(scene_item::Group);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.camera",
            .menuLabel = "Camera",
            .toolLabel = "Create Camera",
            .iconPath = icons / "create-camera.png",
            .tooltip = "Add a node with a Camera component to the scene.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(scene_item::Camera);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.light",
            .menuLabel = "Light",
            .toolLabel = "Create Light",
            .iconPath = icons / "create-light.png",
            .tooltip = "Add a node with a Light component to the scene.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(scene_item::Light);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.environment",
            .menuLabel = "Environment",
            .toolLabel = "Create Environment",
            .iconPath = icons / "create-environment.png",
            .tooltip = "Add a node with an Environment component for scene lighting.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(scene_item::Environment);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.text",
            .menuLabel = "Text",
            .toolLabel = "Create Text",
            .iconPath = icons / "create-text.png",
            .tooltip = "Add an editable text node to the scene.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(scene_item::Text);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        }
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "create.primitive",
            .menuLabel = "Procedural Primitive",
            .toolLabel = "Create Primitive",
            .iconPath = icons / "create-primitive.png",
            .tooltip = "Create a node with editable procedural geometry.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addProceduralPrimitive();
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.cube",
            .menuLabel = "Cube",
            .toolLabel = "Create Cube",
            .iconPath = icons / "create-cube.png",
            .tooltip = "Create a cube node using a Drawable component.",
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
            .menuLabel = "Sphere",
            .toolLabel = "Create Sphere",
            .iconPath = icons / "create-sphere.png",
            .tooltip = "Create a sphere node using a Drawable component.",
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
            .menuLabel = "Plane",
            .toolLabel = "Create Plane",
            .iconPath = icons / "create-plane.png",
            .tooltip = "Create a plane node using a Drawable component.",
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
            .menuLabel = "Cone",
            .toolLabel = "Create Cone",
            .iconPath = icons / "create-cone.png",
            .tooltip = "Create a cone node using a Drawable component.",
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
            .menuLabel = "Cylinder",
            .toolLabel = "Create Cylinder",
            .iconPath = icons / "create-cylinder.png",
            .tooltip = "Create a cylinder node using a Drawable component.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addPrimitive(4);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.torus",
            .menuLabel = "Torus",
            .toolLabel = "Create Torus",
            .iconPath = icons / "create-torus.png",
            .tooltip = "Create a torus node using a Drawable component.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addPrimitive(5);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        }
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "create.instance-from-owner",
            .menuLabel = "Instance from Selected Owner",
            .toolLabel = "Create Drawable Instance",
            .iconPath = icons / "create-instance.png",
            .tooltip = "Create an instance that shares geometry and materials with the selected Drawable owner.",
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
    }, MenuSeparator::AfterAction);

    _workspaces.registerActions({
        {
            .id = "create.physics-domain",
            .menuLabel = "Physics Domain",
            .toolLabel = "Create Physics Domain",
            .iconPath = icons / "create-physics-domain.png",
            .tooltip = "Create a physics domain at the local origin.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(scene_item::PhysicsDomain);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.player",
            .menuLabel = "Player",
            .toolLabel = "Create Player",
            .iconPath = icons / "create-player.png",
            .tooltip = "Add a first-person character with a capsule collider and a camera under the selected physics domain.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(scene_item::Player);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        },
        {
            .id = "create.box-collider",
            .menuLabel = "Box Collider",
            .toolLabel = "Create Box Collider",
            .iconPath = icons / "create-box-collider.png",
            .tooltip = "Add a unit box collider without visible geometry.",
            .execute = [weakDelegate]
            {
                if (auto owner = weakDelegate.lock())
                {
                    owner->addSceneItem(scene_item::BoxCollider);
                }
            },
            .path = "Create Node",
            .workspaceMask = workspaces::SceneSlot
        }
    });
}

}
