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

#include <bg2e/geobuild/Groups.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace bg2e::geobuild {

namespace {

using BoundaryKey = std::tuple<PrimitiveId, SourcePatch, std::vector<SignatureEdge>>;
using BoundaryIndex = std::map<BoundaryKey, std::vector<RegionId>>;

SignaturePoint localPoint(const glm::dmat4& inverse, const glm::dvec3& position)
{
    const auto point = inverse * glm::dvec4(position, 1.0);
    return {point.x == 0.0 ? 0.0 : point.x, point.y == 0.0 ? 0.0 : point.y,
        point.z == 0.0 ? 0.0 : point.z};
}

std::map<PrimitiveId, glm::dmat4> inverseTransforms(const Recipe& recipe)
{
    std::map<PrimitiveId, glm::dmat4> result;
    for (const auto& operand : recipe.operands())
    {
        result.emplace(operand.id, glm::inverse(glm::dmat4(operand.primitive.localTransform)));
    }
    return result;
}

std::vector<SignatureEdge> boundaryOf(const EvaluatedGeometry& mesh, const LogicalRegion& region,
    const glm::dmat4& inverse)
{
    using Edge = std::pair<std::uint64_t, std::uint64_t>;
    std::set<Edge> edges;
    for (const auto triangle : region.triangles)
    {
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            const auto a = mesh.indices[3 * triangle + corner];
            const auto b = mesh.indices[3 * triangle + (corner + 1) % 3];
            const auto [edge, inserted] = edges.emplace(std::minmax(a, b));
            if (!inserted)
            {
                edges.erase(edge);
            }
        }
    }

    std::vector<SignatureEdge> boundary;
    boundary.reserve(edges.size());
    for (const auto& [a, b] : edges)
    {
        SignatureEdge edge{localPoint(inverse, mesh.positions[a]), localPoint(inverse, mesh.positions[b])};
        std::ranges::sort(edge);
        boundary.push_back(edge);
    }
    std::ranges::sort(boundary);
    return boundary;
}

std::vector<SignatureTriangle> trianglesOf(const EvaluatedGeometry& mesh, const LogicalRegion& region,
    const glm::dmat4& inverse)
{
    std::vector<SignatureTriangle> triangles;
    triangles.reserve(region.triangles.size());
    for (const auto triangle : region.triangles)
    {
        SignatureTriangle vertices{
            localPoint(inverse, mesh.positions[mesh.indices[3 * triangle]]),
            localPoint(inverse, mesh.positions[mesh.indices[3 * triangle + 1]]),
            localPoint(inverse, mesh.positions[mesh.indices[3 * triangle + 2]])
        };
        std::ranges::sort(vertices);
        triangles.push_back(vertices);
    }
    std::ranges::sort(triangles);
    return triangles;
}

BoundaryIndex indexBoundaries(const LogicalRegions& revision, const std::map<PrimitiveId, glm::dmat4>& transforms)
{
    BoundaryIndex index;
    for (RegionId id = 0; id < revision.regions.size(); ++id)
    {
        const auto& region = revision.regions[id];
        const auto [operand, patch] = region.source;
        const auto& inverse = transforms.at(operand);
        index[{operand, patch, boundaryOf(*revision.geometry, region, inverse)}].push_back(id);
    }
    return index;
}

}

SurfaceGroups::SurfaceGroups(std::shared_ptr<const LogicalRegions> revision)
    : _revision(std::move(revision))
{
    if (!_revision)
    {
        throw std::invalid_argument("Surface groups require a logical region snapshot");
    }
    _assignments.resize(_revision->regions.size());
}

const LogicalRegions& SurfaceGroups::revision() const
{
    return *_revision;
}

const std::vector<SurfaceGroup>& SurfaceGroups::groups() const
{
    return _groups;
}

const std::vector<std::optional<GroupId>>& SurfaceGroups::assignments() const
{
    return _assignments;
}

std::optional<GroupId> SurfaceGroups::createGroup(std::string label)
{
    if (_lastGroupId == std::numeric_limits<GroupId>::max())
    {
        return std::nullopt;
    }
    _groups.push_back({_lastGroupId + 1, std::move(label)});
    return ++_lastGroupId;
}

bool SurfaceGroups::removeGroup(GroupId group)
{
    const auto found = std::ranges::find(_groups, group, &SurfaceGroup::id);
    if (found == _groups.end())
    {
        return false;
    }
    _groups.erase(found);
    std::ranges::replace(_assignments, std::optional{group}, std::optional<GroupId>{});
    return true;
}

bool SurfaceGroups::assign(const LogicalRegions& revision, std::span<const RegionId> regions,
    std::optional<GroupId> group)
{
    if (&revision != _revision.get() ||
        (group && std::ranges::find(_groups, *group, &SurfaceGroup::id) == _groups.end()) ||
        std::ranges::any_of(regions, [this](RegionId region) { return region >= _assignments.size(); }))
    {
        return false;
    }
    for (const auto region : regions)
    {
        _assignments[region] = group;
    }
    return true;
}

SavedSurfaceGroups SurfaceGroups::save(const Recipe& recipe) const
{
    SavedSurfaceGroups result{.lastGroupId = _lastGroupId, .groups = _groups};
    if (std::ranges::none_of(_assignments, [](const auto& group) { return group.has_value(); }))
    {
        return result;
    }
    const auto transforms = inverseTransforms(recipe);
    const auto index = indexBoundaries(*_revision, transforms);
    for (const auto& [key, candidates] : index)
    {
        const auto& [operand, patch, boundary] = key;
        for (const auto id : candidates)
        {
            if (!_assignments[id])
            {
                continue;
            }
            RegionReference reference{{operand, patch}, boundary, {}};
            if (boundary.empty() || candidates.size() > 1)
            {
                reference.triangles = trianglesOf(*_revision->geometry, _revision->regions[id], transforms.at(operand));
            }
            result.assignments.push_back({std::move(reference), *_assignments[id]});
        }
    }
    return result;
}

SurfaceGroups SurfaceGroups::restore(std::shared_ptr<const LogicalRegions> revision, const Recipe& recipe,
    const SavedSurfaceGroups& saved)
{
    if (saved.signatureVersion != SavedSurfaceGroups::currentSignatureVersion)
    {
        throw std::invalid_argument("Unsupported logical region signature version");
    }
    GroupId previous = 0;
    for (const auto& group : saved.groups)
    {
        if (group.id <= previous || group.id > saved.lastGroupId)
        {
            throw std::invalid_argument("Invalid saved surface group order or ID");
        }
        previous = group.id;
    }

    SurfaceGroups result(std::move(revision));
    result._lastGroupId = saved.lastGroupId;
    result._groups = saved.groups;
    if (saved.assignments.empty())
    {
        return result;
    }
    const auto transforms = inverseTransforms(recipe);
    const auto index = indexBoundaries(*result._revision, transforms);
    std::set<RegionId> matched;
    for (const auto& [reference, group] : saved.assignments)
    {
        const auto [operand, patch] = reference.source;
        const bool finite = std::ranges::all_of(reference.boundary, [](const SignatureEdge& edge)
        {
            return std::ranges::all_of(edge, [](const SignaturePoint& point)
            {
                return std::ranges::all_of(point, [](double value) { return std::isfinite(value); });
            });
        });
        if (!finite)
        {
            continue;
        }
        const auto found = index.find({operand, patch, reference.boundary});
        const auto groupEntry = std::ranges::lower_bound(result._groups, group, {}, &SurfaceGroup::id);
        if (found == index.end() || groupEntry == result._groups.end() || groupEntry->id != group)
        {
            continue;
        }

        const auto& candidates = found->second;
        std::optional<RegionId> match;
        if (reference.triangles.empty())
        {
            if (!reference.boundary.empty() && candidates.size() == 1)
            {
                match = candidates.front();
            }
        }
        else
        {
            for (const auto id : candidates)
            {
                if (trianglesOf(*result._revision->geometry, result._revision->regions[id], transforms.at(operand)) ==
                    reference.triangles)
                {
                    if (match)
                    {
                        match.reset();
                        break;
                    }
                    match = id;
                }
            }
        }
        if (match)
        {
            if (matched.insert(*match).second)
            {
                result._assignments[*match] = group;
            }
            else
            {
                result._assignments[*match].reset();
            }
        }
    }
    return result;
}

}
