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

#include <PrimitiveSolid.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

namespace {

using namespace bg2e::geobuild;
using Index = std::uint64_t;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Geometry primitive solid contract failed");
    }
}

glm::dvec3 position(const manifold::MeshGL64& mesh, Index index)
{
    const auto p = mesh.GetVertPos(index);
    return {p.x, p.y, p.z};
}

void checkTopology(const manifold::MeshGL64& mesh, const glm::dvec3& center)
{
    std::map<std::pair<Index, Index>, std::pair<int, int>> edges;
    for (Index i = 0; i < mesh.NumTri(); ++i)
    {
        const auto indices = mesh.GetTriVerts(i);
        for (int corner = 0; corner < 3; ++corner)
        {
            const auto from = indices[corner];
            const auto to = indices[(corner + 1) % 3];
            require(from < mesh.NumVert() && to < mesh.NumVert() && from != to);
            auto& [count, winding] = edges[std::minmax(from, to)];
            ++count;
            winding += from < to ? 1 : -1;
        }
        const auto a = position(mesh, indices[0]);
        const auto b = position(mesh, indices[1]);
        const auto c = position(mesh, indices[2]);
        require(glm::dot(glm::cross(b - a, c - a), a - center) > 0.0);
    }
    for (const auto& [edge, use] : edges)
    {
        require(use.first == 2 && use.second == 0);
    }
}

std::map<SourcePatch, Index> patchCounts(const PrimitiveMesh& primitive)
{
    std::map<SourcePatch, Index> counts;
    require(primitive.mesh.faceID.size() == primitive.mesh.NumTri());
    for (auto face : primitive.mesh.faceID)
    {
        ++counts[primitive.facePatches.at(face)];
    }
    return counts;
}

void checkPrimitive(PrimitiveKind kind, Index vertices, Index triangles,
    const std::map<SourcePatch, Index>& patches)
{
    Recipe recipe;
    const auto id = recipe.add({.kind = kind}).value();
    const auto primitive = buildPrimitiveMesh(recipe.find(id)->primitive).value();
    require(primitive.mesh.NumVert() == vertices && primitive.mesh.NumTri() == triangles);
    require(primitive.mesh.mergeFromVert.empty() && primitive.mesh.mergeToVert.empty());
    checkTopology(primitive.mesh, glm::dvec3(0.0));
    require(patchCounts(primitive) == patches);

    glm::dvec3 min(0.0);
    glm::dvec3 max(0.0);
    for (Index i = 0; i < vertices; ++i)
    {
        const auto p = position(primitive.mesh, i);
        min = glm::min(min, p);
        max = glm::max(max, p);
    }
    require(glm::length(min + glm::dvec3(0.5)) < 1e-12);
    require(glm::length(max - glm::dvec3(0.5)) < 1e-12);

    const auto duplicate = recipe.duplicate(id).value();
    const auto original = buildPrimitiveSolid(*recipe.find(id)).value();
    const auto copy = buildPrimitiveSolid(*recipe.find(duplicate)).value();
    require(original.operandId == id && copy.operandId == duplicate);
    require(original.originalId != copy.originalId);
    require(original.solid.Status() == manifold::Manifold::Error::NoError);
    require(copy.solid.Status() == manifold::Manifold::Error::NoError);

    for (const float scale : {2.0f, -2.0f})
    {
        auto transformed = recipe.find(id)->primitive;
        transformed.localTransform[0][0] = scale;
        transformed.localTransform[1][0] = 0.25f;
        transformed.localTransform[2][2] = 3.0f;
        transformed.localTransform[3] = {2.0f, 3.0f, 4.0f, 1.0f};
        require(recipe.replace(id, transformed));

        const auto input = buildPrimitiveSolid(*recipe.find(id)).value();
        require(input.operandId == id && input.solid.Status() == manifold::Manifold::Error::NoError);
        const auto mesh = input.solid.GetMeshGL64();
        require(mesh.runOriginalID == std::vector{input.originalId});
        require(input.facePatches == primitive.facePatches);
        require(patchCounts({mesh, input.facePatches}) == patches);
        checkTopology(mesh, glm::dvec3(2.0, 3.0, 4.0));
        require(std::abs(input.solid.Volume() / original.solid.Volume() - 6.0) < 1e-9);
    }
}

}

int main()
{
    checkPrimitive(PrimitiveKind::Cube, 8, 12,
        {{SourcePatch::NegativeX, 2}, {SourcePatch::PositiveX, 2},
         {SourcePatch::NegativeY, 2}, {SourcePatch::PositiveY, 2},
         {SourcePatch::NegativeZ, 2}, {SourcePatch::PositiveZ, 2}});
    checkPrimitive(PrimitiveKind::Cylinder, 64, 124,
        {{SourcePatch::CylinderBottom, 30}, {SourcePatch::CylinderTop, 30}, {SourcePatch::CylinderSide, 64}});
    checkPrimitive(PrimitiveKind::Sphere, 482, 960, {{SourcePatch::SphereExterior, 960}});

    const auto cylinder = buildPrimitiveMesh({.kind = PrimitiveKind::Cylinder, .tessellation = {3, 16}}).value();
    require(cylinder.mesh.NumVert() == 6 && cylinder.mesh.NumTri() == 8);
    checkTopology(cylinder.mesh, glm::dvec3(0.0));

    Primitive sphere{.kind = PrimitiveKind::Sphere, .tessellation = {3, 2}};
    const auto minimum = buildPrimitiveMesh(sphere).value();
    require(minimum.mesh.NumVert() == 5 && minimum.mesh.NumTri() == 6);
    checkTopology(minimum.mesh, glm::dvec3(0.0));
    sphere.tessellation = {std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max()};
    require(!buildPrimitiveMesh(sphere));
}
