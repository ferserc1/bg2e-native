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

void ActionRegistry::registerDrawable()
{
    using command::geometry::Operation;
    const auto action = [weak = _editor._delegate](const char* id, const char* label, const char* tool,
        const char* tooltip, Operation operation)
    {
        return bg2e::ui::ActionDefinition{
            .id = id,
            .menuLabel = label,
            .toolLabel = tool,
            .tooltip = tooltip,
            .execute = [weak, operation]
            {
                if (auto owner = weak.lock())
                {
                    owner->editGeometry(operation);
                }
            },
            .enabled = [weak]
            {
                auto owner = weak.lock();
                return owner && owner->geometryEditAvailable();
            },
            .path = "Drawable",
            .workspaceMask = workspaces::SceneSlot
        };
    };
    _workspaces.registerActions({
        {
            .id = "drawable.convert-primitive",
            .menuLabel = "Convert to Drawable",
            .toolLabel = "Convert to Drawable",
            .tooltip = "Turn the selected procedural primitive into an editable mesh.",
            .execute = [weak = _editor._delegate]
            {
                if (auto owner = weak.lock())
                {
                    owner->convertPrimitive();
                }
            },
            .enabled = [weak = _editor._delegate]
            {
                const auto owner = weak.lock();
                return owner && owner->canConvertPrimitive();
            },
            .path = "Drawable",
            .workspaceMask = workspaces::SceneSlot
        }
    }, bg2e::ui::Toolbar::MenuSeparator::AfterAction);
    _workspaces.registerActions({
        action("geometry.z-up-to-y-up", "Z Up to Y Up", "Convert Z Up to Y Up",
            "Convert the selected geometry from Z-up to Y-up.", Operation::ZUpToYUp),
        action("geometry.center", "Center Geometry", "Center Geometry",
            "Center each selected drawable around its origin.", Operation::Center),
        action("geometry.put-on-floor", "Put on Floor", "Put Geometry on Floor",
            "Move the lowest point of each selected drawable to the floor.", Operation::PutOnFloor),
        action("geometry.centimeters-to-meters", "Centimeters to Meters", "Convert cm to m",
            "Convert the selected geometry from centimeters to meters.", Operation::CentimetersToMeters),
        action("geometry.meters-to-centimeters", "Meters to Centimeters", "Convert m to cm",
            "Convert the selected geometry from meters to centimeters.", Operation::MetersToCentimeters)
    }, bg2e::ui::Toolbar::MenuSeparator::AfterAction);
    _workspaces.registerActions({
        action("geometry.apply-transform", "Apply Transform", "Apply Transform",
            "Bake the local node transform into its drawable and preserve child placement.", Operation::ApplyTransform),
        action("geometry.apply-scale", "Apply Scale", "Apply Scale",
            "Bake the local axis lengths into the drawable and preserve child placement.", Operation::ApplyScale)
    });
}

}
