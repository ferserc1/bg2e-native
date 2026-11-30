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

#include <bg2e/geobuild/ViewportRay.hpp>
#include <bg2e/geo/Mesh.hpp>

#include <utility>

namespace bg2e_composer::workspaces::volume {

std::optional<double> hitOccluder(const bg2e::geobuild::ViewportRay& ray,
    const bg2e::geo::Mesh& mesh, const bg2e::geo::Submesh& range, const glm::mat4& world,
    std::optional<double> limit = std::nullopt,
    std::optional<std::pair<glm::vec3, glm::vec3>> bounds = std::nullopt);

}
