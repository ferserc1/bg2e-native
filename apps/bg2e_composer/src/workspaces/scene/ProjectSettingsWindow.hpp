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

#include "../../ProjectSettings.hpp"
#include <bg2e/ui/Window.hpp>

#include <vector>

namespace bg2e_composer { class AppDelegate; }

namespace bg2e_composer::workspaces::scene {

class ProjectSettingsWindow {
  public:
    ProjectSettingsWindow();

    void open();
    void draw(AppDelegate& delegate);

  private:
    void refresh();
    void drawContents(AppDelegate& delegate);

    bg2e::ui::Window _window;
    ProjectSettings _settings;
    std::vector<std::string> _names;
    uint32_t _editor = 0;
    uint32_t _player = 0;
    std::string _name;
    std::string _validation;
    std::string _status;
};

}
