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

#include <bg2e/geobuild/DrawableAssembly.hpp>

#include <bg2e/draw/Drawable.hpp>

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace bg2e::geobuild {

namespace {

struct GroupRange {
    std::optional<GroupId> id;
    std::string label;
    std::uint32_t indexCount = 0;
    std::uint32_t cursor = 0;
};

}

DrawableAssembly assembleDrawable(const SurfaceVertices& surface, const SurfaceGroups& groups)
{
    if (surface.revision.get() != &groups.revision())
    {
        throw std::invalid_argument("Drawable assembly requires matching surface and group revisions");
    }
    const auto& triangleRegions = surface.revision->triangleRegions;
    if (surface.indices.size() % 3 != 0 || surface.indices.size() / 3 != triangleRegions.size())
    {
        throw std::invalid_argument("Drawable assembly requires one index triple per evaluated triangle");
    }
    if (surface.indices.empty())
    {
        return {};
    }

    constexpr auto indexLimit = std::numeric_limits<std::uint32_t>::max();
    if (surface.indices.size() > indexLimit || surface.vertices.size() > indexLimit)
    {
        throw std::overflow_error("Geometry exceeds Drawable's 32-bit index capacity");
    }
    if (std::ranges::any_of(surface.indices, [&surface](auto index) { return index >= surface.vertices.size(); }))
    {
        throw std::invalid_argument("Baked surface vertex index is out of range");
    }

    std::vector<GroupRange> ranges{{std::nullopt, "Default"}};
    std::map<GroupId, std::size_t> groupRanges;
    for (const auto& group : groups.groups())
    {
        groupRanges.emplace(group.id, ranges.size());
        ranges.push_back({group.id, group.label});
    }

    std::vector<std::size_t> regionRanges;
    regionRanges.reserve(groups.assignments().size());
    for (const auto& group : groups.assignments())
    {
        regionRanges.push_back(group ? groupRanges.at(*group) : 0);
    }
    for (const auto region : triangleRegions)
    {
        ranges.at(regionRanges.at(region)).indexCount += 3;
    }

    DrawableAssembly result;
    auto mesh = std::make_shared<draw::Drawable::Mesh>();
    // The baker already derives normals and tangents from the same projection
    // used for UV0. Keep the complete vertex buffer independent of grouping.
    mesh->vertices = surface.vertices;
    mesh->indices.resize(surface.indices.size());
    std::uint32_t firstIndex = 0;
    for (auto& range : ranges)
    {
        if (range.indexCount == 0)
        {
            continue;
        }
        result.groupSlots.emplace(range.id, static_cast<std::uint32_t>(mesh->submeshes.size()));
        mesh->submeshes.push_back({firstIndex, range.indexCount});
        range.cursor = firstIndex;
        firstIndex += range.indexCount;
    }
    for (std::size_t triangle = 0; triangle < triangleRegions.size(); ++triangle)
    {
        auto& range = ranges[regionRanges[triangleRegions[triangle]]];
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            mesh->indices[range.cursor++] = static_cast<std::uint32_t>(surface.indices[3 * triangle + corner]);
        }
    }

    result.drawable = std::make_shared<draw::Drawable>();
    result.drawable->setMesh(std::move(mesh));
    for (const auto& range : ranges)
    {
        if (range.indexCount == 0)
        {
            continue;
        }
        const auto slot = result.groupSlots.at(range.id);
        result.drawable->setSubmeshName(range.label, slot);
        result.drawable->setSubmeshGroupName(range.label, slot);
        auto& material = result.drawable->materialDefinition(slot);
        material.setName(range.label);
        material.setGroupName(range.label);
    }
    return result;
}

}
