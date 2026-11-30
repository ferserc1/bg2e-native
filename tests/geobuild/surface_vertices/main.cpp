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

#include <bg2e/geobuild/SurfaceVertices.hpp>

#include <cmath>
#include <map>
#include <stdexcept>

namespace {

using namespace bg2e::geobuild;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Surface vertex baking contract failed");
    }
}

auto plane(bool reverse)
{
    auto mesh = std::make_shared<EvaluatedGeometry>();
    mesh->positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    mesh->indices = reverse ? std::vector<std::uint64_t>{0, 2, 1, 0, 3, 2} :
        std::vector<std::uint64_t>{0, 1, 2, 0, 2, 3};
    mesh->triangleSources.assign(2, {1, SourcePatch::PositiveZ});
    return extractLogicalRegions(mesh);
}

glm::vec2 uv(const SurfaceVertices& surface, const glm::vec3& position)
{
    for (const auto& vertex : surface.vertices)
    {
        if (vertex.position == position)
        {
            return vertex.texCoord0;
        }
    }
    throw std::runtime_error("Missing surface position");
}

void checkPlanarProjection()
{
    const auto revision = plane(false);
    const auto first = bakeSurfaceVertices(revision, glm::mat4(1.0f));
    glm::mat4 adjacent(1.0f);
    adjacent[3][0] = 1.0f;
    const auto second = bakeSurfaceVertices(plane(true), adjacent);
    require(first.revision == revision && first.vertices.size() == 4 && second.vertices.size() == 4);
    require(uv(first, {1, 0, 0}) == uv(second, {0, 0, 0}));
    require(uv(first, {1, 1, 0}) == uv(second, {0, 1, 0}));
    require(uv(second, {1, 0, 0}) - uv(second, {0, 0, 0}) == glm::vec2(1, 0));

    glm::mat4 slanted(1.0f);
    slanted[0] = {2, 0, 1, 0};
    slanted[1] = {0, 3, 1, 0};
    slanted[3] = {4, 5, 6, 1};
    const auto oblique = bakeSurfaceVertices(revision, slanted);
    const auto opposing = bakeSurfaceVertices(plane(true), slanted);
    const auto origin = uv(oblique, {0, 0, 0});
    const auto u = uv(oblique, {1, 0, 0}) - origin;
    const auto v = uv(oblique, {0, 1, 0}) - origin;
    require(std::abs(glm::length(u) - std::sqrt(5.0f)) < 1e-5f);
    require(std::abs(glm::length(v) - std::sqrt(10.0f)) < 1e-5f);
    require(std::abs(glm::dot(u, v) - 1.0f) < 1e-5f);
    require(origin == uv(opposing, {0, 0, 0}));
    require(uv(oblique, {1, 1, 0}) == uv(opposing, {1, 1, 0}));
    require(uv(first, {0, 0, 0}) == glm::vec2(0, 0));
}

void checkChartAnchor()
{
    auto mesh = std::make_shared<EvaluatedGeometry>();
    mesh->positions = {{0, 0, 0}, {0, 1, 0}, {-1, 0, 0}, {0, 0, -1}};
    mesh->indices = {0, 1, 2, 1, 0, 3};
    mesh->triangleSources.assign(2, {1, SourcePatch::SphereExterior});
    glm::mat4 transform(1.0f);
    transform[3] = {2, 3, 4, 1};
    const auto surface = bakeSurfaceVertices(extractLogicalRegions(mesh), transform);
    auto corner = [&surface](std::size_t index)
    {
        return surface.vertices.at(surface.indices.at(index)).texCoord0;
    };
    require(corner(0) == glm::vec2(2, 3));
    require(corner(0) == corner(4));
    require(corner(1) != corner(3));
}

void checkCurved(PrimitiveKind kind)
{
    Recipe recipe;
    require(recipe.add({.kind = kind}).has_value());
    const auto mesh = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe));
    const auto surface = bakeSurfaceVertices(extractLogicalRegions(mesh), glm::mat4(1.0f));
    require(surface.indices.size() == mesh->indices.size());
    require(surface.vertices.size() > mesh->positions.size());
    require(surface.vertices.size() < surface.indices.size());

    bool seam = false;
    std::map<std::uint64_t, glm::vec2> firstUV;
    for (std::size_t i = 0; i < mesh->indices.size(); ++i)
    {
        const auto& vertex = surface.vertices.at(surface.indices[i]);
        require(vertex.position == glm::vec3(mesh->positions[mesh->indices[i]]));
        require(std::isfinite(vertex.texCoord0.x) && std::isfinite(vertex.texCoord0.y));
        require(vertex.texCoord0 == vertex.texCoord1);
        require(std::abs(glm::length(vertex.normal) - 1.0f) < 1e-5f);
        require(std::abs(glm::length(vertex.tangent) - 1.0f) < 1e-5f);
        require(std::abs(glm::dot(vertex.normal, vertex.tangent)) < 1e-5f);
        const auto [entry, inserted] = firstUV.try_emplace(mesh->indices[i], vertex.texCoord0);
        seam |= !inserted && entry->second != vertex.texCoord0;
    }
    require(seam);
}

}

int main()
{
    checkPlanarProjection();
    checkChartAnchor();
    checkCurved(PrimitiveKind::Cylinder);
    checkCurved(PrimitiveKind::Sphere);
}
