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

void ActionRegistry::registerShortcuts()
{
    const auto weakDelegate = _editor._delegate;

    _workspaces.registerActions({
        {
            .id = "volume.cancel-interaction",
            .menuLabel = "Cancel Current Edit",
            .toolLabel = "Cancel Current Edit",
            .tooltip = "Cancel the active manipulation or dismiss the current editing interaction.",
            .execute = [weakDelegate]
            {
                if (const auto delegate = weakDelegate.lock())
                {
                    delegate->cancelVolumeInteraction();
                }
            },
            .shortcut = {.key = bg2e::app::KeyEvent::KeyEscape},
            .workspaceMask = workspaces::GeometryBuilderSlot
        }
    });
}

}
