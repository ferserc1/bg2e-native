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

#include "ViewportOcclusion.hpp"

#include <bg2e/math/RayTriangle.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace bg2e_composer::workspaces::volume {

std::optional<double> hitOccluder(const bg2e::geobuild::ViewportRay& ray,
    const bg2e::geo::Mesh& mesh, const bg2e::geo::Submesh& range, const glm::mat4& world,
    std::optional<double> limit, std::optional<std::pair<glm::vec3, glm::vec3>> bounds)
{
    const glm::dmat4 localToWorld(world);
    const auto determinant = glm::determinant(localToWorld);
    if (!std::isfinite(determinant) || determinant == 0.0 ||
        range.firstIndex > mesh.indices.size() || range.indexCount > mesh.indices.size() - range.firstIndex)
    {
        return std::nullopt;
    }
    const auto inverse = glm::inverse(localToWorld);
    const auto origin = glm::dvec3(inverse * glm::dvec4(ray.worldOrigin, 1));
    const auto direction = glm::dvec3(inverse * glm::dvec4(ray.worldDirection, 0));
    auto nearest = limit.value_or(std::numeric_limits<double>::infinity());
    if (bounds)
    {
        double entry = 0.0;
        double exit = nearest;
        for (int axis = 0; axis < 3; ++axis)
        {
            const auto lo = bounds->first[axis] - origin[axis];
            const auto hi = bounds->second[axis] - origin[axis];
            if (direction[axis] == 0.0)
            {
                if (lo > 0.0 || hi < 0.0)
                {
                    return std::nullopt;
                }
                continue;
            }
            const auto interval = std::minmax({lo / direction[axis], hi / direction[axis]});
            entry = std::max(entry, interval.first);
            exit = std::min(exit, interval.second);
            if (entry > exit)
            {
                return std::nullopt;
            }
        }
    }
    const bg2e::math::TriangleRayQuery query(origin, direction);
    std::optional<double> result;
    const auto end = std::size_t(range.firstIndex) + range.indexCount;
    for (std::size_t i = range.firstIndex; i + 2 < end; i += 3)
    {
        const auto hit = query.intersect(mesh.vertices[mesh.indices[i]].position,
            mesh.vertices[mesh.indices[i + 1]].position, mesh.vertices[mesh.indices[i + 2]].position);
        if (hit && *hit <= nearest)
        {
            result = nearest = *hit;
        }
    }
    return result;
}

}
