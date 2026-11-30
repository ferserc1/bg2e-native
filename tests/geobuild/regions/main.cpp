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
#include <cmath>
#include <iterator>
#include <set>
#include <stdexcept>
#include <utility>

namespace {

using namespace bg2e::geobuild;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Logical region contract failed");
    }
}

auto extract(const Recipe& recipe)
{
    const auto geometry = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe));
    const auto regions = extractLogicalRegions(geometry);
    require(regions->geometry == geometry);
    require(regions->triangleRegions.size() == geometry->triangleSources.size());

    std::size_t count = 0;
    for (RegionId id = 0; id < regions->regions.size(); ++id)
    {
        const auto& region = regions->regions[id];
        require(!region.triangles.empty() && region.area > 0.0);
        for (const auto triangle : region.triangles)
        {
            require(regions->triangleRegions.at(triangle) == id);
            const auto& source = geometry->triangleSources.at(triangle);
            require(source.operandId == region.source.operandId && source.patch == region.source.patch);
            ++count;
        }
    }
    require(count == geometry->triangleSources.size());
    return regions;
}

Primitive box(float width, float height, float depth)
{
    Primitive primitive;
    primitive.localTransform[0][0] = width;
    primitive.localTransform[1][1] = height;
    primitive.localTransform[2][2] = depth;
    return primitive;
}

std::ptrdiff_t eulerCharacteristic(const EvaluatedGeometry& geometry, const LogicalRegion& region)
{
    std::set<std::uint64_t> vertices;
    std::set<std::pair<std::uint64_t, std::uint64_t>> edges;
    for (const auto triangle : region.triangles)
    {
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            const auto a = geometry.indices[3 * triangle + corner];
            const auto b = geometry.indices[3 * triangle + (corner + 1) % 3];
            vertices.insert(a);
            edges.emplace(std::minmax(a, b));
        }
    }
    return std::ssize(vertices) - std::ssize(edges) + std::ssize(region.triangles);
}

void checkWall(bool window)
{
    Recipe recipe;
    const auto wall = recipe.add(box(6.0f, 3.0f, 0.3f)).value();
    require(recipe.add(box(1.0f, window ? 1.0f : 4.0f, 1.0f), BooleanOperation::Subtract).has_value());
    const auto result = extract(recipe);

    std::size_t fronts = 0;
    double totalArea = 0;
    for (const auto& region : result->regions)
    {
        if (region.source.operandId != wall || region.source.patch != SourcePatch::PositiveZ)
        {
            continue;
        }
        ++fronts;
        totalArea += region.area;
        require(std::abs(region.boundsMin.z - 0.15) < 1e-7);
        require(std::abs(region.boundsMax.z - 0.15) < 1e-7);
        require(std::abs(region.boundsMin.y + 1.5) < 1e-7);
        require(std::abs(region.boundsMax.y - 1.5) < 1e-7);
        require(eulerCharacteristic(*result->geometry, region) == (window ? 0 : 1));
    }
    require(fronts == (window ? 1 : 2));
    require(std::abs(totalArea - (window ? 17.0 : 15.0)) < 1e-7);
}

void checkContact()
{
    // Two coplanar triangles share an edge but retain distinct operand IDs.
    // The final triangle shares just vertex 0 with the first triangle.
    const auto geometry = std::make_shared<const EvaluatedGeometry>(EvaluatedGeometry{
        {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}, {-1, 0, 0}, {0, -1, 0}},
        {0, 1, 2, 2, 1, 3, 0, 4, 5},
        {{1, SourcePatch::PositiveZ}, {2, SourcePatch::PositiveZ}, {1, SourcePatch::PositiveZ}}
    });
    const auto regions = extractLogicalRegions(geometry);
    require(regions->triangleRegions == std::vector<RegionId>{0, 1, 2});
    require(regions->regions.size() == 3);
    for (const auto& region : regions->regions)
    {
        require(region.triangles.size() == 1 && region.area == 0.5);
    }
}

void checkPrimitive(PrimitiveKind kind, std::size_t expectedCount, SourcePatch patch)
{
    Recipe recipe;
    const auto id = recipe.add({.kind = kind}).value();
    const auto result = extract(recipe);
    require(result->regions.size() == expectedCount);
    std::size_t matches = 0;
    for (const auto& region : result->regions)
    {
        require(region.source.operandId == id && region.triangles.size() > 1);
        if (region.source.patch == patch)
        {
            ++matches;
        }
    }
    require(matches == 1);
}

}

int main()
{
    require(extract(Recipe{})->regions.empty());
    checkWall(true);
    checkWall(false);
    checkContact();
    checkPrimitive(PrimitiveKind::Cube, 6, SourcePatch::PositiveZ);
    checkPrimitive(PrimitiveKind::Cylinder, 3, SourcePatch::CylinderSide);
    checkPrimitive(PrimitiveKind::Sphere, 1, SourcePatch::SphereExterior);
}
