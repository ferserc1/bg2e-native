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

void ActionRegistry::registerVolume()
{
    const auto weakDelegate = _editor._delegate;

    _workspaces.registerActions({
        {
            .id = "volume.apply",
            .menuLabel = "Apply",
            .toolLabel = "Apply Volume",
            .tooltip = "Apply the current geometry builder draft to the scene and leave the builder.",
            .execute = [weakDelegate]
            {
                if (const auto delegate = weakDelegate.lock())
                {
                    delegate->applyVolume();
                }
            },
            .enabled = [weakDelegate]
            {
                const auto delegate = weakDelegate.lock();
                return delegate && delegate->volumePublicationAvailable();
            },
            .path = "Volume",
            .workspaceMask = workspaces::GeometryBuilderSlot
        },
        {
            .id = "volume.cancel",
            .menuLabel = "Cancel",
            .toolLabel = "Cancel Volume Edit",
            .tooltip = "Leave the geometry builder without applying the current draft.",
            .execute = [weakDelegate]
            {
                if (const auto delegate = weakDelegate.lock())
                {
                    delegate->cancelVolume();
                }
            },
            .path = "Volume",
            .workspaceMask = workspaces::GeometryBuilderSlot
        }
    });
}

}
