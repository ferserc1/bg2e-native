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

#include <bg2e/geobuild/RegionPicking.hpp>

#include <bg2e/math/RayTriangle.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace bg2e::geobuild {

namespace {

struct TriangleHit {
    std::size_t offset;
    double distance;
};

bool sharesVertex(const std::vector<std::uint64_t>& indices, std::size_t a, std::size_t b)
{
    for (std::size_t i = 0; i < 3; ++i)
    {
        for (std::size_t j = 0; j < 3; ++j)
        {
            if (indices[a + i] == indices[b + j])
            {
                return true;
            }
        }
    }
    return false;
}

double tieTolerance(double distance)
{
    return 1e-8 + 32.0 * std::numeric_limits<double>::epsilon() * distance;
}

}

std::optional<RegionHit> pickRegion(std::shared_ptr<const LogicalRegions> revision,
    const ViewportRayInput& input, std::optional<double> maxSceneDistance)
{
    const auto ray = buildViewportRay(input);
    if (!revision || !ray || (maxSceneDistance && (!std::isfinite(*maxSceneDistance) || *maxSceneDistance < 0.0)))
    {
        return std::nullopt;
    }

    const math::TriangleRayQuery query(ray->localOrigin, ray->localDirection);
    const auto& mesh = *revision->geometry;
    const auto limit = maxSceneDistance.value_or(std::numeric_limits<double>::infinity());
    auto nearest = limit;
    std::vector<TriangleHit> candidates;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
    {
        const auto hit = query.intersect(mesh.positions[mesh.indices[i]],
            mesh.positions[mesh.indices[i + 1]], mesh.positions[mesh.indices[i + 2]]);
        if (hit && *hit <= limit && *hit - nearest <= tieTolerance(nearest))
        {
            candidates.push_back({i, *hit});
            nearest = std::min(nearest, *hit);
        }
    }
    if (candidates.empty())
    {
        return std::nullopt;
    }

    const auto closest = std::ranges::min_element(candidates, {}, &TriangleHit::distance);
    auto region = revision->triangleRegions[closest->offset / 3];
    auto distance = closest->distance;
    for (const auto& candidate : candidates)
    {
        if (candidate.distance - nearest > tieTolerance(nearest) ||
            !sharesVertex(mesh.indices, candidate.offset, closest->offset))
        {
            continue;
        }
        const auto id = revision->triangleRegions[candidate.offset / 3];
        if (id < region)
        {
            region = id;
            distance = candidate.distance;
        }
        else if (id == region)
        {
            distance = std::min(distance, candidate.distance);
        }
    }

    return RegionHit{std::move(revision), region, ray->localOrigin + distance * ray->localDirection,
        ray->worldOrigin + distance * ray->worldDirection, distance};
}

}
