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

#include <bg2e/geobuild/OperandPicking.hpp>

#include "PrimitiveSolid.hpp"
#include <bg2e/math/RayTriangle.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace bg2e::geobuild {

namespace {

bool intersectsBounds(const ViewportRay& ray, const OperandPreview& preview, double limit)
{
    double entry = 0.0;
    for (int axis = 0; axis < 3; ++axis)
    {
        const auto origin = ray.localOrigin[axis];
        const auto direction = ray.localDirection[axis];
        const auto low = preview.boundsMin[axis];
        const auto high = preview.boundsMax[axis];
        if (direction == 0.0)
        {
            if (origin < low || origin > high)
            {
                return false;
            }
            continue;
        }

        const auto interval = std::minmax({(low - origin) / direction, (high - origin) / direction});
        entry = std::max(entry, interval.first);
        limit = std::min(limit, interval.second);
        if (entry > limit)
        {
            return false;
        }
    }
    return true;
}

}

OperandRevision::OperandRevision(Recipe recipe)
    : _recipe(std::move(recipe))
{
    _previews.reserve(_recipe.operands().size());
    for (const auto& operand : _recipe.operands())
    {
        auto primitive = buildPrimitiveMesh(operand.primitive);
        if (!primitive)
        {
            throw std::invalid_argument("Operand tessellation exceeds the supported index range");
        }
        OperandPreview preview{operand.id, {}, std::move(primitive->mesh.triVerts),
            glm::dvec3(std::numeric_limits<double>::infinity()),
            glm::dvec3(-std::numeric_limits<double>::infinity())};
        const glm::dmat4 transform(operand.primitive.localTransform);
        preview.positions.reserve(primitive->mesh.NumVert());
        for (std::size_t i = 0; i < primitive->mesh.NumVert(); ++i)
        {
            const auto vertex = primitive->mesh.GetVertPos(i);
            const auto position = glm::dvec3(transform * glm::dvec4(vertex.x, vertex.y, vertex.z, 1.0));
            preview.positions.push_back(position);
            preview.boundsMin = glm::min(preview.boundsMin, position);
            preview.boundsMax = glm::max(preview.boundsMax, position);
        }
        if (glm::determinant(glm::dmat3(transform)) < 0.0)
        {
            for (std::size_t i = 0; i < preview.indices.size(); i += 3)
            {
                std::swap(preview.indices[i + 1], preview.indices[i + 2]);
            }
        }
        _previews.push_back(std::move(preview));
    }
}

const Recipe& OperandRevision::recipe() const
{
    return _recipe;
}

const std::vector<OperandPreview>& OperandRevision::previews() const
{
    return _previews;
}

std::optional<OperandPick> pickOperands(std::shared_ptr<const OperandRevision> revision,
    const ViewportRayInput& input, std::optional<double> maxSceneDistance)
{
    const auto ray = buildViewportRay(input);
    if (!revision || !ray || (maxSceneDistance && (!std::isfinite(*maxSceneDistance) || *maxSceneDistance < 0.0)))
    {
        return std::nullopt;
    }
    const auto limit = maxSceneDistance.value_or(std::numeric_limits<double>::infinity());
    const math::TriangleRayQuery query(ray->localOrigin, ray->localDirection);
    OperandPick result{std::move(revision), {}};
    for (const auto& preview : result.revision->previews())
    {
        if (!intersectsBounds(*ray, preview, limit))
        {
            continue;
        }
        auto closest = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < preview.indices.size(); i += 3)
        {
            const auto distance = query.intersect(preview.positions[preview.indices[i]],
                preview.positions[preview.indices[i + 1]], preview.positions[preview.indices[i + 2]]);
            if (distance && *distance < closest && *distance <= limit)
            {
                closest = *distance;
            }
        }
        if (std::isfinite(closest))
        {
            result.hits.push_back({preview.id, closest});
        }
    }
    std::ranges::sort(result.hits, [](const auto& lhs, const auto& rhs)
    {
        return std::tie(lhs.distance, lhs.id) < std::tie(rhs.distance, rhs.id);
    });
    return result;
}

}
