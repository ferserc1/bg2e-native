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

#include <bg2e/geobuild/Evaluation.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
#include <utility>

namespace {

using namespace bg2e::geobuild;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Geometry evaluation contract failed");
    }
}

Primitive box(float width, float height, float depth, float x = 0.0f)
{
    Primitive primitive;
    primitive.localTransform[0][0] = width;
    primitive.localTransform[1][1] = height;
    primitive.localTransform[2][2] = depth;
    primitive.localTransform[3][0] = x;
    return primitive;
}

auto mesh(const Recipe& recipe)
{
    auto geometry = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe));
    require(geometry && geometry->indices.size() == 3 * geometry->triangleSources.size());
    return geometry;
}

double volume(const EvaluatedGeometry& geometry)
{
    double result = 0;
    for (std::size_t i = 0; i < geometry.indices.size(); i += 3)
    {
        const auto& a = geometry.positions.at(geometry.indices[i]);
        const auto& b = geometry.positions.at(geometry.indices[i + 1]);
        const auto& c = geometry.positions.at(geometry.indices[i + 2]);
        result += glm::dot(a, glm::cross(b, c)) / 6.0;
    }
    return result;
}

std::size_t root(const std::vector<std::size_t>& parents, std::size_t index)
{
    while (index != parents[index])
    {
        index = parents[index];
    }
    return index;
}

std::size_t components(const EvaluatedGeometry& geometry, std::optional<PrimitiveId> frontOf = std::nullopt)
{
    const auto count = geometry.triangleSources.size();
    std::map<std::pair<std::uint64_t, std::uint64_t>, std::size_t> edges;
    std::vector<std::size_t> parents(count);
    std::iota(parents.begin(), parents.end(), 0);
    std::vector<std::size_t> selected;
    for (std::size_t triangle = 0; triangle < count; ++triangle)
    {
        const auto source = geometry.triangleSources[triangle];
        if (frontOf && (source.operandId != *frontOf || source.patch != SourcePatch::PositiveZ))
        {
            continue;
        }
        selected.push_back(triangle);
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            const auto a = geometry.indices[3 * triangle + corner];
            const auto b = geometry.indices[3 * triangle + (corner + 1) % 3];
            const auto [edge, inserted] = edges.emplace(std::minmax(a, b), triangle);
            if (!inserted)
            {
                parents[root(parents, triangle)] = root(parents, edge->second);
            }
        }
    }
    std::set<std::size_t> roots;
    for (const auto triangle : selected)
    {
        roots.insert(root(parents, triangle));
    }
    return roots.size();
}

void checkWall(float cutterHeight, std::size_t expectedComponents)
{
    Recipe recipe;
    const auto wall = recipe.add(box(6.0f, 3.0f, 0.3f)).value();
    const auto cutter = recipe.add(box(1.0f, cutterHeight, 1.0f), BooleanOperation::Subtract).value();
    const auto geometry = mesh(recipe);
    require(components(*geometry) == expectedComponents);
    require(components(*geometry, wall) == expectedComponents);
    require(std::abs(volume(*geometry) - (18.0 - std::min(3.0f, cutterHeight)) * 0.3) < 1e-6);

    std::set<SourcePatch> jambs;
    for (std::size_t triangle = 0; triangle < geometry->triangleSources.size(); ++triangle)
    {
        const auto& a = geometry->positions[geometry->indices[3 * triangle]];
        const auto& b = geometry->positions[geometry->indices[3 * triangle + 1]];
        const auto& c = geometry->positions[geometry->indices[3 * triangle + 2]];
        for (const double x : {-0.5, 0.5})
        {
            if (std::abs(a.x - x) < 1e-9 && std::abs(b.x - x) < 1e-9 && std::abs(c.x - x) < 1e-9)
            {
                const auto source = geometry->triangleSources[triangle];
                const auto patch = x < 0 ? SourcePatch::NegativeX : SourcePatch::PositiveX;
                require(source.operandId == cutter && source.patch == patch);
                require(glm::cross(b - a, c - a).x * x < 0.0);
                jambs.insert(patch);
            }
        }
    }
    require(jambs.size() == 2);
}

void checkOrderAndEmpty()
{
    Recipe recipe;
    require(mesh(recipe)->indices.empty());
    const auto seed = recipe.add(box(1, 1, 1)).value();
    const auto disjoint = recipe.add(box(1, 1, 1, 3), BooleanOperation::Intersect).value();
    const auto empty = mesh(recipe);
    require(empty->positions.empty() && empty->indices.empty() && empty->triangleSources.empty());

    const auto refill = recipe.add(box(1, 1, 1, 3)).value();
    const auto restored = mesh(recipe);
    require(std::abs(volume(*restored) - 1.0) < 1e-9);
    for (const auto source : restored->triangleSources)
    {
        require(source.operandId == refill);
    }

    // Moving the union before the intersection preserves the latter's role.
    require(recipe.move(refill, 1));
    require(recipe.find(seed)->operation == std::nullopt);
    require(recipe.find(disjoint)->operation == BooleanOperation::Intersect);
    require(std::abs(volume(*mesh(recipe)) - 1.0) < 1e-9);

    // A different refill location makes order change the resulting volume.
    require(recipe.replace(refill, box(1, 1, 1, 5)));
    require(mesh(recipe)->indices.empty());
    require(recipe.move(refill, 2));
    require(std::abs(volume(*mesh(recipe)) - 1.0) < 1e-9);
}

void checkUnion(float offset, double expectedVolume)
{
    Recipe recipe;
    const auto first = recipe.add(box(1, 1, 1)).value();
    const auto second = recipe.add(box(1, 1, 1, offset)).value();
    const auto geometry = mesh(recipe);
    require(std::abs(volume(*geometry) - expectedVolume) < 1e-9);
    require(components(*geometry) == 1);
    for (const auto source : geometry->triangleSources)
    {
        require(source.operandId == first || source.operandId == second);
    }
}

void checkInvalidInput()
{
    Recipe recipe;
    require(recipe.add(box(1, 1, 1)).has_value());
    const auto huge = std::numeric_limits<std::uint32_t>::max();
    const auto invalid = recipe.add({.kind = PrimitiveKind::Sphere, .tessellation = {huge, huge}}).value();
    const auto error = std::get<EvaluationError>(evaluate(recipe));
    require(error.code == EvaluationErrorCode::InvalidInput && error.operandId == invalid);
}

}

int main()
{
    checkWall(4.0f, 2);
    checkWall(1.0f, 1);
    checkUnion(0.5f, 1.5);
    checkUnion(0.0f, 1.0);
    checkUnion(1.0f, 2.0); // Coplanar contact.
    checkOrderAndEmpty();
    checkInvalidInput();
}
