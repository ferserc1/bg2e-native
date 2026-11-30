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

#include "PrimitiveSolid.hpp"

#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace bg2e::geobuild {

namespace {

using Index = std::uint64_t;

Index addFace(PrimitiveMesh& result, SourcePatch patch)
{
    const auto id = result.facePatches.size();
    result.facePatches.push_back(patch);
    return id;
}

void addTriangle(PrimitiveMesh& result, Index face, Index a, Index b, Index c)
{
    auto& mesh = result.mesh;
    mesh.triVerts.insert(mesh.triVerts.end(), {a, b, c});
    mesh.faceID.push_back(face);
}

void addQuad(PrimitiveMesh& result, SourcePatch patch, Index a, Index b, Index c, Index d)
{
    const auto face = addFace(result, patch);
    addTriangle(result, face, a, b, c);
    addTriangle(result, face, a, c, d);
}

PrimitiveMesh cubeMesh()
{
    PrimitiveMesh result;
    result.mesh.vertProperties = {
        -0.5, -0.5, -0.5,   0.5, -0.5, -0.5,
         0.5,  0.5, -0.5,  -0.5,  0.5, -0.5,
        -0.5, -0.5,  0.5,   0.5, -0.5,  0.5,
         0.5,  0.5,  0.5,  -0.5,  0.5,  0.5
    };
    addQuad(result, SourcePatch::NegativeX, 0, 4, 7, 3);
    addQuad(result, SourcePatch::PositiveX, 1, 2, 6, 5);
    addQuad(result, SourcePatch::NegativeY, 0, 1, 5, 4);
    addQuad(result, SourcePatch::PositiveY, 3, 7, 6, 2);
    addQuad(result, SourcePatch::NegativeZ, 0, 3, 2, 1);
    addQuad(result, SourcePatch::PositiveZ, 4, 5, 6, 7);
    return result;
}

void addRing(PrimitiveMesh& result, Index segments, double radius, double y)
{
    auto& positions = result.mesh.vertProperties;
    for (Index i = 0; i < segments; ++i)
    {
        const auto angle = 2.0 * std::numbers::pi * static_cast<double>(i) /
            static_cast<double>(segments);
        positions.insert(positions.end(), {radius * std::cos(angle), y, radius * std::sin(angle)});
    }
}

PrimitiveMesh cylinderMesh(Index segments)
{
    PrimitiveMesh result;
    addRing(result, segments, 0.5, -0.5);
    addRing(result, segments, 0.5, 0.5);
    const auto bottom = addFace(result, SourcePatch::CylinderBottom);
    const auto top = addFace(result, SourcePatch::CylinderTop);
    for (Index i = 1; i + 1 < segments; ++i)
    {
        addTriangle(result, bottom, 0, i, i + 1);
        addTriangle(result, top, segments, segments + i + 1, segments + i);
    }
    for (Index i = 0; i < segments; ++i)
    {
        const auto next = (i + 1) % segments;
        addQuad(result, SourcePatch::CylinderSide, i, i + segments, next + segments, next);
    }
    return result;
}

PrimitiveMesh sphereMesh(Index segments, Index divisions)
{
    PrimitiveMesh result;
    result.mesh.vertProperties = {0.0, -0.5, 0.0};
    for (Index latitude = 1; latitude < divisions; ++latitude)
    {
        const auto angle = std::numbers::pi * static_cast<double>(latitude) /
            static_cast<double>(divisions);
        addRing(result, segments, 0.5 * std::sin(angle), -0.5 * std::cos(angle));
    }
    const auto north = result.mesh.NumVert();
    result.mesh.vertProperties.insert(result.mesh.vertProperties.end(), {0.0, 0.5, 0.0});

    const auto lastRing = north - segments;
    for (Index i = 0; i < segments; ++i)
    {
        const auto next = (i + 1) % segments;
        addTriangle(result, addFace(result, SourcePatch::SphereExterior), 0, 1 + i, 1 + next);
        addTriangle(result, addFace(result, SourcePatch::SphereExterior), north, lastRing + next, lastRing + i);
    }
    for (Index ring = 1; ring < lastRing; ring += segments)
    {
        for (Index i = 0; i < segments; ++i)
        {
            const auto next = (i + 1) % segments;
            addQuad(result, SourcePatch::SphereExterior,
                ring + i, ring + segments + i, ring + segments + next, ring + next);
        }
    }
    return result;
}

}

std::optional<PrimitiveMesh> buildPrimitiveMesh(const Primitive& primitive)
{
    const Index segments = primitive.tessellation.radialSegments;
    const Index divisions = primitive.tessellation.latitudeSegments;
    // Manifold uses signed int halfedge indices internally.
    constexpr Index maxTriangles = std::numeric_limits<int>::max() / 3;
    switch (primitive.kind)
    {
    case PrimitiveKind::Cube:
        return cubeMesh();
    case PrimitiveKind::Cylinder:
        if (segments <= (maxTriangles + 4) / 4)
        {
            return cylinderMesh(segments);
        }
        break;
    case PrimitiveKind::Sphere:
        if (divisions - 1 <= maxTriangles / (2 * segments))
        {
            return sphereMesh(segments, divisions);
        }
        break;
    }
    return std::nullopt;
}

std::optional<PrimitiveSolid> buildPrimitiveSolid(const Operand& operand)
{
    auto geometry = buildPrimitiveMesh(operand.primitive);
    if (!geometry)
    {
        return std::nullopt;
    }
    auto& mesh = geometry->mesh;
    const auto originalId = manifold::Manifold::ReserveIDs(1);
    mesh.runOriginalID = {originalId};
    mesh.runIndex = {0, mesh.triVerts.size()};

    manifold::mat3x4 transform;
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 3; ++row)
        {
            transform[column][row] = operand.primitive.localTransform[column][row];
        }
    }

    // Manifold reverses winding for reflections and retains the source IDs.
    return PrimitiveSolid{
        manifold::Manifold(mesh).Transform(transform), operand.id, originalId,
        std::move(geometry->facePatches)
    };
}

}
