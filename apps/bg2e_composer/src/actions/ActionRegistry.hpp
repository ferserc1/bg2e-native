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

#pragma once

#include <bg2e/ui/Workspace.hpp>

namespace bg2e_composer {

class EditorUi;

namespace actions {

class ActionRegistry {
  public:
    ActionRegistry(bg2e::ui::WorkspaceCollection& workspaces, EditorUi& editor);

    void registerActions();

  private:
    void registerFile();
    void registerEdit();
    void registerView();
    void registerCreateNode();
    void registerDrawable();
    void registerVolume();
    void registerSimulation();
    void registerWindow();
    void registerShortcuts();

    bg2e::ui::WorkspaceCollection& _workspaces;
    EditorUi& _editor;
};

}
}
