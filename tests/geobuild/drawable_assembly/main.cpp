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

#include <bg2e/draw/Drawable.hpp>
#include <bg2e/geobuild/DrawableAssembly.hpp>

#include <array>
#include <cmath>
#include <map>
#include <stdexcept>

namespace {

using namespace bg2e::geobuild;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Drawable assembly contract failed");
    }
}

auto bake(const Recipe& recipe)
{
    const auto geometry = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe));
    return bakeSurfaceVertices(extractLogicalRegions(geometry), glm::mat4(1.0f));
}

void checkGeometry(const SurfaceVertices& surface, const SurfaceGroups& groups, const DrawableAssembly& result)
{
    require(result.drawable && !result.drawable->isLoaded() && !result.drawable->engine());
    const auto& mesh = *result.drawable->mesh();
    require(mesh.vertices.size() == surface.vertices.size());
    require(mesh.indices.size() == surface.indices.size());
    require(mesh.submeshes.size() == result.groupSlots.size());
    std::uint32_t end = 0;
    for (const auto& range : mesh.submeshes)
    {
        require(range.firstIndex == end && range.indexCount > 0 && range.indexCount % 3 == 0);
        end += range.indexCount;
    }
    require(end == mesh.indices.size());
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i)
    {
        const auto& vertex = mesh.vertices[i];
        const auto& baked = surface.vertices[i];
        require(vertex.position == baked.position && vertex.normal == baked.normal);
        require(vertex.texCoord0 == baked.texCoord0 && vertex.texCoord1 == baked.texCoord1);
        require(vertex.tangent == baked.tangent);
        require(std::abs(glm::length(vertex.normal) - 1.0f) < 1e-5f);
        require(std::abs(glm::length(vertex.tangent) - 1.0f) < 1e-5f);
        require(std::abs(glm::dot(vertex.normal, vertex.tangent)) < 1e-5f);
    }

    using Triangle = std::array<std::uint32_t, 3>;
    std::map<std::pair<std::uint32_t, Triangle>, std::size_t> expected;
    for (std::size_t triangle = 0; triangle < surface.revision->triangleRegions.size(); ++triangle)
    {
        const auto region = surface.revision->triangleRegions[triangle];
        const auto slot = result.groupSlots.at(groups.assignments()[region]);
        Triangle indices{};
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            indices[corner] = static_cast<std::uint32_t>(surface.indices[3 * triangle + corner]);
        }
        ++expected[{slot, indices}];
    }
    for (std::uint32_t slot = 0; slot < mesh.submeshes.size(); ++slot)
    {
        const auto range = mesh.submeshes[slot];
        for (auto i = range.firstIndex; i < range.firstIndex + range.indexCount; i += 3)
        {
            const Triangle triangle{mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]};
            for (const auto index : triangle)
            {
                require(index < mesh.vertices.size());
            }
            const auto& a = mesh.vertices[triangle[0]];
            const auto& b = mesh.vertices[triangle[1]];
            const auto& c = mesh.vertices[triangle[2]];
            const auto outward = glm::cross(b.position - a.position, c.position - a.position);
            require(glm::dot(outward, a.normal + b.normal + c.normal) > 0.0f);
            const auto entry = expected.find({slot, triangle});
            require(entry != expected.end());
            if (--entry->second == 0)
            {
                expected.erase(entry);
            }
        }
    }
    require(expected.empty());
}

void checkGroups()
{
    Recipe recipe;
    auto wall = Primitive{};
    wall.localTransform[0][0] = 6.0f;
    wall.localTransform[1][1] = 3.0f;
    wall.localTransform[2][2] = 0.3f;
    const auto owner = recipe.add(wall).value();
    auto cutter = Primitive{};
    cutter.localTransform[1][1] = 4.0f;
    require(recipe.add(cutter, BooleanOperation::Subtract).has_value());
    const auto surface = bake(recipe);
    SurfaceGroups groups(surface.revision);
    const auto defaultOnly = assembleDrawable(surface, groups);
    require(defaultOnly.groupSlots.size() == 1 && defaultOnly.groupSlots.at(std::nullopt) == 0);
    checkGeometry(surface, groups, defaultOnly);

    std::vector<RegionId> fronts;
    for (RegionId id = 0; id < surface.revision->regions.size(); ++id)
    {
        const auto source = surface.revision->regions[id].source;
        if (source.operandId == owner && source.patch == SourcePatch::PositiveZ)
        {
            fronts.push_back(id);
        }
    }
    require(fronts.size() == 2);
    const auto first = groups.createGroup("First").value();
    const auto unused = groups.createGroup("Unused").value();
    const auto last = groups.createGroup("Last").value();
    require(groups.assign(*surface.revision, std::span(fronts).first(1), last));
    require(groups.assign(*surface.revision, std::span(fronts).last(1), first));
    const auto mixed = assembleDrawable(surface, groups);
    require(mixed.groupSlots.size() == 3 && !mixed.groupSlots.contains(unused));
    require(groups.groups().size() == 3);
    require(mixed.groupSlots.at(std::nullopt) == 0 && mixed.groupSlots.at(first) == 1 && mixed.groupSlots.at(last) == 2);
    require(mixed.drawable->submeshName(1) == "First");
    require(mixed.drawable->submeshGroupName(2) == "Last");
    require(mixed.drawable->materialDefinition(2).groupName() == "Last");
    checkGeometry(surface, groups, mixed);
    auto material = mixed.drawable->materialDefinition(1);
    material.setName("Edited material");
    mixed.drawable->setMaterial(material, 1);
    require(mixed.drawable->materialDefinition(1).name() == "Edited material");
    checkGeometry(surface, groups, mixed);

    require(groups.assign(*surface.revision, fronts, first));
    const auto combined = assembleDrawable(surface, groups);
    require(combined.groupSlots.size() == 2 && !combined.groupSlots.contains(last));
    checkGeometry(surface, groups, combined);

    const auto other = bake(recipe);
    try
    {
        assembleDrawable(other, groups);
    }
    catch (const std::invalid_argument&)
    {
        return;
    }
    require(false);
}

}

int main()
{
    checkGroups();

    Recipe recipe;
    const auto empty = bake(recipe);
    SurfaceGroups groups(empty.revision);
    require(groups.createGroup("Unused").has_value());
    const auto result = assembleDrawable(empty, groups);
    require(!result.drawable && result.groupSlots.empty());

    require(recipe.add({.kind = PrimitiveKind::Cylinder}).has_value());
    const auto pillar = bake(recipe);
    const SurfaceGroups pillarGroups(pillar.revision);
    checkGeometry(pillar, pillarGroups, assembleDrawable(pillar, pillarGroups));
}
