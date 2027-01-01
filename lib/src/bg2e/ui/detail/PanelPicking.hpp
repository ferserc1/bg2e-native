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
#include <cmath>
#include <cstdint>
#include <limits>

namespace bg2e::ui::detail {

struct PanelHit {
    uint64_t id = 0;
    double distance = std::numeric_limits<double>::infinity();
    glm::dvec2 uv{0};
};

// The supplied axes run from the center to the right and top edges. Solve
// in their basis so rotated children of non-uniformly scaled nodes work too.
inline void pickPanel(PanelHit& hit, const geobuild::ViewportRay& ray, const glm::dmat4& viewProjection,
    uint64_t id, glm::dvec3 center, glm::dvec3 x, glm::dvec3 y)
{
    const auto normal = glm::cross(x, y);
    const double denominator = glm::dot(normal, ray.worldDirection);
    if (!(denominator < 0))
    {
        return;
    }
    const double distance = glm::dot(normal, center - ray.worldOrigin) / denominator;
    if (!(distance >= 0 && distance < hit.distance))
    {
        return;
    }
    const auto point = ray.worldOrigin + distance * ray.worldDirection;
    const auto clip = viewProjection * glm::dvec4(point, 1);
    if (!(clip.w > 0 && clip.z >= 0 && clip.z <= clip.w))
    {
        return;
    }
    const auto offset = point - center;
    const double area = glm::dot(normal, normal);
    if (!(area > 0 && std::isfinite(area)))
    {
        return;
    }
    const double u = 0.5 + 0.5 * glm::dot(glm::cross(offset, y), normal) / area;
    const double v = 0.5 - 0.5 * glm::dot(glm::cross(x, offset), normal) / area;
    if (u >= 0 && u < 1 && v >= 0 && v < 1)
    {
        hit = {id, distance, {u, v}};
    }
}

}
