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
#include <bg2e/geobuild/RegionPicking.hpp>
#include <bg2e/geobuild/SurfaceVertices.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <source_location>
#include <stdexcept>

namespace {

using namespace bg2e::geobuild;

void require(bool condition, std::source_location location = std::source_location::current())
{
    if (!condition)
    {
        throw std::runtime_error("Region picking contract failed at line " + std::to_string(location.line()));
    }
}

ViewportRayInput aim(glm::dvec3 eye, glm::dvec3 target)
{
    ViewportRayInput input;
    input.cursor = {130, 145};
    input.viewportOrigin = {30, 45};
    input.viewportSize = {200, 200};
    const glm::dvec3 up = glm::abs(glm::normalize(target - eye)).y > 0.9
        ? glm::dvec3(0, 0, 1) : glm::dvec3(0, 1, 0);
    input.view = glm::lookAt(eye, target, up);
    input.projection = glm::orthoRH_ZO(-1.0, 1.0, -1.0, 1.0, 0.125, 100.0);
    return input;
}

auto regions(const Recipe& recipe)
{
    return extractLogicalRegions(std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe)));
}

void checkWall()
{
    Recipe recipe;
    Primitive wall;
    wall.localTransform[0][0] = 6.0f;
    wall.localTransform[1][1] = 3.0f;
    wall.localTransform[2][2] = 0.3f;
    const auto wallId = recipe.add(wall).value();
    Primitive cut;
    cut.localTransform[1][1] = 4.0f;
    const auto cutter = recipe.add(cut, BooleanOperation::Subtract).value();
    const auto revision = regions(recipe);
    const auto leftRay = aim({-2, 0, 4}, {-2, 0, 0});
    const auto left = pickRegion(revision, leftRay).value();
    const auto right = pickRegion(revision, aim({2, 0, 4}, {2, 0, 0})).value();
    require(left.region != right.region);
    for (const auto id : {left.region, right.region})
    {
        const auto source = revision->regions[id].source;
        require(source.operandId == wallId && source.patch == SourcePatch::PositiveZ);
    }
    require(!pickRegion(revision, aim({0, 0, 4}, {0, 0, 0})));
    require(!pickRegion(revision, leftRay, left.distance - 0.01));
    require(pickRegion(revision, leftRay, left.distance).has_value());

    auto jambRay = aim({7, 2, 3}, {8, 2, 3});
    jambRay.builderToWorld = glm::scale(glm::dmat4(1.0), glm::dvec3(2, 4, 3));
    jambRay.builderToWorld[3] = {7, 2, 3, 1};
    const auto jamb = pickRegion(revision, jambRay).value();
    const auto source = revision->regions[jamb.region].source;
    require(source.operandId == cutter && source.patch == SourcePatch::PositiveX);
    require(glm::length(jamb.localPosition - glm::dvec3(0.5, 0, 0)) < 1e-10);
    require(glm::length(jamb.worldPosition - glm::dvec3(8, 2, 3)) < 1e-10);
    require(std::abs(jamb.distance - 0.875) < 1e-10);

    SurfaceGroups groups(revision);
    require(groups.assign(*revision, std::array{left.region}, groups.createGroup("Brick")));
    const auto regrouped = pickRegion(revision, leftRay).value();
    require(regrouped.region == left.region && regrouped.distance == left.distance);
    const auto newer = regions(recipe);
    require(left.isCurrent(*revision) && !left.isCurrent(*newer));
    require(!pickRegion(regions(Recipe{}), leftRay));
}

void checkSeam()
{
    Recipe recipe;
    require(recipe.add({.kind = PrimitiveKind::Sphere}).has_value());
    const auto revision = regions(recipe);
    const auto baked = bakeSurfaceVertices(revision, glm::mat4(1.0f));
    const auto& mesh = *revision->geometry;
    using Edge = std::pair<std::uint64_t, std::uint64_t>;
    std::map<Edge, std::array<glm::vec2, 2>> previous;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
    {
        for (std::size_t j = 0; j < 3; ++j)
        {
            auto a = i + j;
            auto b = i + (j + 1) % 3;
            if (mesh.indices[a] > mesh.indices[b])
            {
                std::swap(a, b);
            }
            const Edge edge{mesh.indices[a], mesh.indices[b]};
            const std::array uv{baked.vertices[baked.indices[a]].texCoord0,
                baked.vertices[baked.indices[b]].texCoord0};
            const auto [other, inserted] = previous.try_emplace(edge, uv);
            if (!inserted && other->second != uv)
            {
                const auto midpoint = 0.5 * (mesh.positions[edge.first] + mesh.positions[edge.second]);
                const auto hit = pickRegion(revision, aim(glm::normalize(midpoint) * 4.0, midpoint)).value();
                require(revision->regions[hit.region].source.patch == SourcePatch::SphereExterior);
                require(glm::length(hit.localPosition - midpoint) < 1e-9);
                return;
            }
        }
    }
    require(false);
}

void checkEdgeAndNearerLayer()
{
    auto mesh = std::make_shared<EvaluatedGeometry>();
    mesh->positions = {{0,-1,0}, {0,1,0}, {-1,0,0}, {1,0,0},
        {-0.25,-0.25,1e-9}, {0.25,-0.25,1e-9}, {0,0.25,1e-9}};
    mesh->indices = {0,1,2, 1,0,3};
    mesh->triangleSources = {{1, SourcePatch::PositiveZ}, {2, SourcePatch::PositiveZ}};
    const auto edge = aim({0, 0, 3}, {0, 0, 0});
    const auto edgeRevision = extractLogicalRegions(std::make_shared<const EvaluatedGeometry>(*mesh));
    require(pickRegion(edgeRevision, edge)->region == 0);
    require(pickRegion(edgeRevision, aim({0.1, 0, 3}, {0.1, 0, 0}))->region == 1);

    mesh->indices.insert(mesh->indices.end(), {4,5,6});
    mesh->triangleSources.push_back({3, SourcePatch::PositiveZ});
    const auto layers = extractLogicalRegions(mesh);
    require(pickRegion(layers, edge)->region == 2);
    require(!pickRegion(layers, edge, -1));
    require(!pickRegion(nullptr, edge));
}

}

int main()
{
    checkWall();
    checkSeam();
    checkEdgeAndNearerLayer();
}
