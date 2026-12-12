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
#include "../workspaces/common/WorkspaceSlots.hpp"

namespace bg2e_composer::actions {

void ActionRegistry::registerSimulation()
{
    _workspaces.registerActions({
        {
            .id = "simulation.stop",
            .menuLabel = "Stop Simulation",
            .toolLabel = "Stop Simulation",
            .tooltip = "Discard the preview and return to the authored scene.",
            .execute = [weak = _editor.weak_from_this()]
            {
                if (auto ui = weak.lock())
                {
                    ui->requestWorkspace(workspaces::SceneSlot);
                }
            },
            .shortcut = {.key = bg2e::app::KeyEvent::KeyEscape},
            .path = "Simulation",
            .workspaceMask = workspaces::SimulationSlot
        }
    });
}

}
