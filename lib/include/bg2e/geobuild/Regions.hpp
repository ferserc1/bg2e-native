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

#include <bg2e/geobuild/Evaluation.hpp>

#include <cstddef>
#include <memory>
#include <vector>

namespace bg2e::geobuild {

// Zero-based index in one LogicalRegions snapshot.
using RegionId = std::size_t;

struct LogicalRegion {
    TriangleSource source;
    std::vector<std::size_t> triangles;
    double area;
    glm::dvec3 boundsMin;
    glm::dvec3 boundsMax;
};

struct LogicalRegions {
    std::shared_ptr<const EvaluatedGeometry> geometry;
    std::vector<RegionId> triangleRegions;
    std::vector<LogicalRegion> regions;
};

// Pass a successful evaluation snapshot. Throws std::invalid_argument for null.
// IDs are assigned in order of the first triangle in each region.
BG2E_API std::shared_ptr<const LogicalRegions> extractLogicalRegions(
    std::shared_ptr<const EvaluatedGeometry> geometry);

}
