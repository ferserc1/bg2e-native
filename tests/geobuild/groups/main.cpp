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
#include <stdexcept>

namespace {

using namespace bg2e::geobuild;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Surface group contract failed");
    }
}

auto extract(const Recipe& recipe)
{
    return extractLogicalRegions(std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe)));
}

auto reordered(const LogicalRegions& original)
{
    auto mesh = std::make_shared<EvaluatedGeometry>(*original.geometry);
    std::ranges::reverse(mesh->triangleSources);
    std::ranges::reverse(mesh->indices);
    return extractLogicalRegions(mesh);
}

Primitive box(float width, float height, float depth)
{
    Primitive primitive;
    primitive.localTransform[0][0] = width;
    primitive.localTransform[1][1] = height;
    primitive.localTransform[2][2] = depth;
    return primitive;
}

std::array<RegionId, 2> wallFronts(const LogicalRegions& regions, PrimitiveId wall)
{
    std::vector<RegionId> fronts;
    for (RegionId id = 0; id < regions.regions.size(); ++id)
    {
        const auto region = regions.regions[id].source;
        if (region.operandId == wall && region.patch == SourcePatch::PositiveZ)
        {
            fronts.push_back(id);
        }
    }
    require(fronts.size() == 2);
    if (regions.regions[fronts[0]].boundsMin.x > regions.regions[fronts[1]].boundsMin.x)
    {
        std::swap(fronts[0], fronts[1]);
    }
    return {fronts[0], fronts[1]};
}

void checkWallGroups()
{
    Recipe recipe;
    const auto wall = recipe.add(box(6.0f, 3.0f, 0.3f)).value();
    const auto cut = recipe.add(box(1.0f, 4.0f, 1.0f), BooleanOperation::Subtract).value();
    const auto revision = extract(recipe);
    const auto fronts = wallFronts(*revision, wall);
    SurfaceGroups groups(revision);
    const auto red = groups.createGroup("Red").value();
    const auto blue = groups.createGroup("Blue").value();
    require(groups.assign(*revision, std::span(fronts).first(1), red));
    require(groups.assign(*revision, std::span(fronts).last(1), blue));
    const auto saved = groups.save(recipe);
    require(saved.assignments.size() == 2);

    Recipe reopenedRecipe;
    require(reopenedRecipe.add(box(6.0f, 3.0f, 0.3f)) == wall);
    require(reopenedRecipe.add(box(1.0f, 4.0f, 1.0f), BooleanOperation::Subtract) == cut);
    const auto reorderedRevision = reordered(*extract(reopenedRecipe));
    const auto reorderedFronts = wallFronts(*reorderedRevision, wall);
    auto restored = SurfaceGroups::restore(reorderedRevision, reopenedRecipe, saved);
    require(restored.groups()[0].label == "Red" && restored.groups()[1].label == "Blue");
    require(restored.assignments()[reorderedFronts[0]] == red);
    require(restored.assignments()[reorderedFronts[1]] == blue);
    require(!restored.assign(*revision, fronts, red));
    const std::array invalid{reorderedFronts[0], reorderedRevision->regions.size()};
    require(!restored.assign(*reorderedRevision, invalid, blue));
    require(restored.assignments()[reorderedFronts[0]] == red);

    require(restored.assign(*reorderedRevision, reorderedFronts, blue));
    require(restored.assignments()[reorderedFronts[0]] == blue);
    require(restored.assign(*reorderedRevision, std::span(reorderedFronts).first(1), std::nullopt));
    require(!restored.assignments()[reorderedFronts[0]]);
    require(restored.assignments()[reorderedFronts[1]] == blue);
    require(restored.removeGroup(blue));
    require(!restored.assignments()[reorderedFronts[1]]);
    auto restoredAgain = SurfaceGroups::restore(reorderedRevision, reopenedRecipe, restored.save(reopenedRecipe));
    require(restoredAgain.createGroup("Green").value() > blue);

    require(recipe.replace(cut, box(1.0f, 1.0f, 1.0f)));
    const auto window = SurfaceGroups::restore(extract(recipe), recipe, saved);
    require(std::ranges::none_of(window.assignments(), [](auto group) { return group.has_value(); }));
}

void checkClosedPatch()
{
    Recipe recipe;
    require(recipe.add({.kind = PrimitiveKind::Sphere}).has_value());
    const auto revision = extract(recipe);
    SurfaceGroups groups(revision);
    const auto group = groups.createGroup("Sphere").value();
    constexpr std::array<RegionId, 1> only{0};
    require(groups.assign(*revision, only, group));
    const auto saved = groups.save(recipe);
    require(saved.assignments.size() == 1);
    require(saved.assignments[0].region.boundary.empty());
    require(!saved.assignments[0].region.triangles.empty());
    require(SurfaceGroups::restore(reordered(*revision), recipe, saved).assignments()[0] == group);

    auto conflict = saved;
    conflict.assignments.push_back(saved.assignments[0]);
    require(!SurfaceGroups::restore(revision, recipe, conflict).assignments()[0]);
}

void checkBoundaryCollision()
{
    Recipe recipe;
    const auto operand = recipe.add({}).value();
    auto mesh = std::make_shared<EvaluatedGeometry>();
    mesh->positions = {
        {-1, -1, -0.0}, {1, -1, 0}, {0, 1, 0}, {0, 0, 1},
        {-1, -1, 0}, {1, -1, 0}, {0, 1, 0}, {0, 0, -1}
    };
    mesh->indices = {0, 1, 3, 1, 2, 3, 2, 0, 3, 4, 5, 7, 5, 6, 7, 6, 4, 7};
    mesh->triangleSources.assign(6, {operand, SourcePatch::PositiveZ});
    const auto revision = extractLogicalRegions(mesh);
    SurfaceGroups groups(revision);
    const auto first = groups.createGroup("First").value();
    const auto second = groups.createGroup("Second").value();
    require(groups.assign(*revision, std::array<RegionId, 1>{0}, first));
    require(groups.assign(*revision, std::array<RegionId, 1>{1}, second));
    const auto saved = groups.save(recipe);
    require(saved.assignments.size() == 2);
    require(saved.assignments[0].region.boundary == saved.assignments[1].region.boundary);
    require(saved.assignments[0].region.triangles != saved.assignments[1].region.triangles);
    const auto restored = SurfaceGroups::restore(reordered(*revision), recipe, saved);
    require(restored.assignments()[0] == second && restored.assignments()[1] == first);

    auto duplicate = std::make_shared<EvaluatedGeometry>(*mesh);
    duplicate->positions[7] = mesh->positions[3];
    const auto ambiguous = SurfaceGroups::restore(extractLogicalRegions(duplicate), recipe, saved);
    require(!ambiguous.assignments()[0] && !ambiguous.assignments()[1]);
}

}

int main()
{
    checkWallGroups();
    checkClosedPatch();
    checkBoundaryCollision();
}
