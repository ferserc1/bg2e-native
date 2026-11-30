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

#include <bg2e/geo/Vertex.hpp>
#include <bg2e/geobuild/Regions.hpp>

namespace bg2e::geobuild {

struct SurfaceVertices {
    std::shared_ptr<const LogicalRegions> revision;
    std::vector<geo::Vertex> vertices;
    // Triangle order matches the evaluated geometry, including for regrouping.
    std::vector<std::uint64_t> indices;
};

// Pass the owner-to-world affine matrix at evaluation time. Positions, normals
// and tangents stay owner-local. Throws for an invalid transform or values
// outside the representable vertex format.
BG2E_API SurfaceVertices bakeSurfaceVertices(std::shared_ptr<const LogicalRegions> revision,
    const glm::mat4& ownerToWorld);

}
