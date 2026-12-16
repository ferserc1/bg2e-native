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

#include "command/Dispatcher.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace bg2e::scene { class Component; class Node; }

namespace bg2e_composer {

class AppDelegate;
namespace workspaces::scene { class SceneWorkspace; }

using SubmitToolCommand = std::function<bg2e::app::CommandResult(
    std::unique_ptr<bg2e::app::Command>, command::Boundary, command::Effects)>;
using ComponentTool = std::function<void(
    const std::shared_ptr<bg2e::scene::Component>&, const SubmitToolCommand&)>;

class ProjectTools {
  public:
    void addComponentTool(ComponentTool tool);

  private:
    friend class workspaces::scene::SceneWorkspace;

    std::vector<ComponentTool> _tools;

    void draw(const std::shared_ptr<AppDelegate>& delegate, bg2e::scene::Node& node) const;
};

// Project builds supply this function in place of the empty registration.
void registerProjectTools(ProjectTools& tools);

}
