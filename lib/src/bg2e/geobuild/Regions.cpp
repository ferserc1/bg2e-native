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

#include <bg2e/geobuild/Regions.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

namespace bg2e::geobuild {

namespace {

constexpr auto unassigned = std::numeric_limits<std::size_t>::max();
using Neighbors = std::array<std::size_t, 3>;

std::vector<Neighbors> buildAdjacency(const EvaluatedGeometry& geometry)
{
    const auto count = geometry.triangleSources.size();
    std::vector<Neighbors> adjacent(count, {unassigned, unassigned, unassigned});

    // Map each undirected edge to its first halfedge. Manifold topology has
    // at most two incident triangles on each edge.
    using Edge = std::pair<std::uint64_t, std::uint64_t>;
    std::map<Edge, std::size_t> halfedges;
    for (std::size_t triangle = 0; triangle < count; ++triangle)
    {
        const auto& source = geometry.triangleSources[triangle];
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            const auto halfedge = 3 * triangle + corner;
            const auto from = geometry.indices[halfedge];
            const auto to = geometry.indices[3 * triangle + (corner + 1) % 3];
            const auto [edge, inserted] = halfedges.try_emplace(std::minmax(from, to), halfedge);
            if (inserted)
            {
                continue;
            }

            const auto other = edge->second / 3;
            const auto& otherSource = geometry.triangleSources[other];
            if (source.operandId == otherSource.operandId && source.patch == otherSource.patch)
            {
                adjacent[triangle][corner] = other;
                adjacent[other][edge->second % 3] = triangle;
            }
            halfedges.erase(edge);
        }
    }
    return adjacent;
}

}

std::shared_ptr<const LogicalRegions> extractLogicalRegions(std::shared_ptr<const EvaluatedGeometry> geometry)
{
    if (!geometry)
    {
        throw std::invalid_argument("Logical regions require an evaluation snapshot");
    }

    auto result = std::make_shared<LogicalRegions>();
    result->geometry = std::move(geometry);
    const auto& mesh = *result->geometry;
    const auto adjacent = buildAdjacency(mesh);
    auto& triangleRegions = result->triangleRegions;
    triangleRegions.resize(mesh.triangleSources.size(), unassigned);

    for (std::size_t seed = 0; seed < triangleRegions.size(); ++seed)
    {
        if (triangleRegions[seed] != unassigned)
        {
            continue;
        }

        const RegionId id = result->regions.size();
        const auto& firstPosition = mesh.positions[mesh.indices[3 * seed]];
        auto& region = result->regions.emplace_back(
            LogicalRegion{mesh.triangleSources[seed], {seed}, 0.0, firstPosition, firstPosition});
        triangleRegions[seed] = id;

        // Reuse the region's triangle list as the flood-fill queue.
        for (std::size_t i = 0; i < region.triangles.size(); ++i)
        {
            const auto triangle = region.triangles[i];
            const auto& a = mesh.positions[mesh.indices[3 * triangle]];
            const auto& b = mesh.positions[mesh.indices[3 * triangle + 1]];
            const auto& c = mesh.positions[mesh.indices[3 * triangle + 2]];
            region.area += 0.5 * glm::length(glm::cross(b - a, c - a));
            region.boundsMin = glm::min(region.boundsMin, glm::min(a, glm::min(b, c)));
            region.boundsMax = glm::max(region.boundsMax, glm::max(a, glm::max(b, c)));

            for (const auto neighbor : adjacent[triangle])
            {
                if (neighbor != unassigned && triangleRegions[neighbor] == unassigned)
                {
                    triangleRegions[neighbor] = id;
                    region.triangles.push_back(neighbor);
                }
            }
        }
    }
    return result;
}

}
