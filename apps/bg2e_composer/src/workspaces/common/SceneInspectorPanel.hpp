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

#include <bg2e/ui/SceneTree.hpp>
#include <bg2e/ui/ComponentInspector.hpp>

#include <functional>
#include <memory>

namespace bg2e_composer {

class AppDelegate;

namespace workspaces::common {

struct SceneInspectorPanel {
    bg2e::ui::SceneTree tree;
    bg2e::ui::ComponentInspector components;

    // With no editor, both widgets operate in selection-only mode.
    void draw(const std::shared_ptr<AppDelegate>& delegate,
        const std::function<void(bg2e::scene::Node*)>& editor = {});
};

}
}
