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

#include <bg2e/math/glm.hpp>

#include <cmath>
#include <optional>

namespace bg2e::math {

// Align one coordinate axis with the ray by shearing the triangles relative
// to its origin. Shared edges then use the same two endpoint calculations.
struct TriangleRayQuery {
    glm::dvec3 origin;
    glm::dvec3 direction;
    int x;
    int y;
    int z;

    TriangleRayQuery(glm::dvec3 rayOrigin, glm::dvec3 rayDirection)
        : origin(rayOrigin), direction(rayDirection), x(0), y(0), z(0)
    {
        const auto magnitude = glm::abs(direction);
        for (int axis = 1; axis < 3; ++axis)
        {
            if (magnitude[axis] > magnitude[z])
            {
                z = axis;
            }
        }
        x = (z + 1) % 3;
        y = (z + 2) % 3;
    }

    glm::dvec3 project(glm::dvec3 point) const
    {
        point -= origin;
        return {point[x] - (direction[x] / direction[z]) * point[z],
            point[y] - (direction[y] / direction[z]) * point[z], point[z] / direction[z]};
    }

    std::optional<double> intersect(const glm::dvec3& a, const glm::dvec3& b, const glm::dvec3& c) const
    {
        const auto u = project(a);
        const auto v = project(b);
        const auto w = project(c);
        const double e0 = v.x * w.y - v.y * w.x;
        const double e1 = w.x * u.y - w.y * u.x;
        const double e2 = u.x * v.y - u.y * v.x;
        if ((e0 < 0.0 || e1 < 0.0 || e2 < 0.0) && (e0 > 0.0 || e1 > 0.0 || e2 > 0.0))
        {
            return std::nullopt;
        }
        const auto sum = e0 + e1 + e2;
        if (sum == 0.0)
        {
            return std::nullopt;
        }
        const auto distance = (e0 * u.z + e1 * v.z + e2 * w.z) / sum;
        return std::isfinite(distance) && distance >= 0.0 ? std::optional{distance} : std::nullopt;
    }
};

}
