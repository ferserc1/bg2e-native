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

#include <bg2e/geo/cone.hpp>

#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace bg2e::geo {

void createConeBase(
    float radius,
    float height,
    uint32_t slices,
    bool invertFaces,
    std::function<void(VertexPNUT)> vertexCallback,
    std::function<void(uint32_t)> indexCallback,
    std::function<void(uint32_t, uint32_t)> submeshCallback
)
{
    if (slices < 3 || slices > std::numeric_limits<uint32_t>::max() / 6)
    {
        throw std::invalid_argument("Invalid cone slice count");
    }

    const float halfHeight = height / 2.0f;
    const float angleStep = 2.0f * std::numbers::pi_v<float> / float(slices);
    const auto triangle = [&](uint32_t a, uint32_t b, uint32_t c)
    {
        indexCallback(a);
        indexCallback(invertFaces ? c : b);
        indexCallback(invertFaces ? b : c);
    };

    // The base and side have separate vertices for their normals and UVs.
    const glm::vec3 baseNormal{0.0f, -1.0f, 0.0f};
    const glm::vec3 baseTangent{-1.0f, 0.0f, 0.0f};
    vertexCallback({{0.0f, -halfHeight, 0.0f}, baseNormal, {0.5f, 0.5f}, baseTangent});
    for (uint32_t i = 0; i < slices; ++i)
    {
        const float angle = angleStep * float(i);
        const float x = std::sin(angle);
        const float z = std::cos(angle);
        vertexCallback({{x * radius, -halfHeight, z * radius}, baseNormal,
                        {0.5f - 0.5f * x, 0.5f - 0.5f * z}, baseTangent});
        triangle(0, 1 + (i + 1) % slices, 1 + i);
    }
    const uint32_t baseIndexCount = slices * 3;
    submeshCallback(0, baseIndexCount);

    const float slope = std::atan2(radius, height);
    const float radialNormal = std::cos(slope);
    const float verticalNormal = std::sin(slope);
    const auto sideVertex = [&](float angle, float u, bool atTip)
    {
        const float x = std::sin(angle);
        const float z = std::cos(angle);
        return VertexPNUT{
            atTip ? glm::vec3{0.0f, halfHeight, 0.0f} : glm::vec3{x * radius, -halfHeight, z * radius},
            {x * radialNormal, verticalNormal, z * radialNormal},
            {u, atTip ? 1.0f : 0.0f},
            {z, 0.0f, -x}
        };
    };

    const uint32_t rimStart = slices + 1;
    for (uint32_t i = 0; i <= slices; ++i)
    {
        const float angle = (i == slices) ? 0.0f : angleStep * float(i);
        vertexCallback(sideVertex(angle, float(i) / float(slices), false));
    }

    // One tip vertex per triangle keeps the UVs local to that slice.
    const uint32_t tipStart = rimStart + slices + 1;
    for (uint32_t i = 0; i < slices; ++i)
    {
        const float midpoint = float(i) + 0.5f;
        vertexCallback(sideVertex(angleStep * midpoint, midpoint / float(slices), true));
        triangle(rimStart + i, rimStart + i + 1, tipStart + i);
    }
    submeshCallback(baseIndexCount, slices * 3);
}

bg2e::geo::MeshP* createConeP(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshP>();
    createConeBase(
        radius,
        height,
        slices,
        invertFaces,
        [&](VertexPNUT vertex)
        {
            result->vertices.push_back({vertex.position});
        },
        [&](uint32_t index)
        {
            result->indices.push_back(index);
        },
        [&](uint32_t start, uint32_t count)
        {
            result->submeshes.push_back({start, count});
        });
    return result.release();
}

bg2e::geo::MeshPC* createConePC(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPC>();
    createConeBase(
        radius,
        height,
        slices,
        invertFaces,
        [&](VertexPNUT vertex)
        {
            result->vertices.push_back({vertex.position,
                                        {1.0f, 1.0f, 1.0f, 1.0f}});
        },
        [&](uint32_t index)
        {
            result->indices.push_back(index);
        },
        [&](uint32_t start, uint32_t count)
        {
            result->submeshes.push_back({start, count});
        });
    return result.release();
}

bg2e::geo::MeshPN* createConePN(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPN>();
    createConeBase(
        radius,
        height,
        slices,
        invertFaces,
        [&](VertexPNUT vertex)
        {
            result->vertices.push_back({vertex.position,
                                        vertex.normal});
        },
        [&](uint32_t index)
        {
            result->indices.push_back(index);
        },
        [&](uint32_t start, uint32_t count)
        {
            result->submeshes.push_back({start, count});
        });
    return result.release();
}

bg2e::geo::MeshPU* createConePU(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPU>();
    createConeBase(
        radius,
        height,
        slices,
        invertFaces,
        [&](VertexPNUT vertex)
        {
            result->vertices.push_back({vertex.position,
                                        vertex.texCoord0});
        },
        [&](uint32_t index)
        {
            result->indices.push_back(index);
        },
        [&](uint32_t start, uint32_t count)
        {
            result->submeshes.push_back({start, count});
        });
    return result.release();
}

bg2e::geo::MeshPNU* createConePNU(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNU>();
    createConeBase(
        radius,
        height,
        slices,
        invertFaces,
        [&](VertexPNUT vertex)
        {
            result->vertices.push_back({vertex.position,
                                        vertex.normal,
                                        vertex.texCoord0});
        },
        [&](uint32_t index)
        {
            result->indices.push_back(index);
        },
        [&](uint32_t start, uint32_t count)
        {
            result->submeshes.push_back({start, count});
        });
    return result.release();
}

bg2e::geo::MeshPNC* createConePNC(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNC>();
    createConeBase(
        radius,
        height,
        slices,
        invertFaces,
        [&](VertexPNUT vertex)
        {
            result->vertices.push_back({vertex.position,
                                        vertex.normal,
                                        {1.0f, 1.0f, 1.0f, 1.0f}});
        },
        [&](uint32_t index)
        {
            result->indices.push_back(index);
        },
        [&](uint32_t start, uint32_t count)
        {
            result->submeshes.push_back({start, count});
        });
    return result.release();
}

bg2e::geo::MeshPNUC* createConePNUC(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNUC>();
    createConeBase(
        radius,
        height,
        slices,
        invertFaces,
        [&](VertexPNUT vertex)
        {
            result->vertices.push_back({vertex.position,
                                        vertex.normal,
                                        vertex.texCoord0,
                                        {1.0f, 1.0f, 1.0f, 1.0f}});
        },
        [&](uint32_t index)
        {
            result->indices.push_back(index);
        },
        [&](uint32_t start, uint32_t count)
        {
            result->submeshes.push_back({start, count});
        });
    return result.release();
}

bg2e::geo::MeshPNUT* createConePNUT(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNUT>();
    createConeBase(
        radius,
        height,
        slices,
        invertFaces,
        [&](VertexPNUT vertex)
        {
            result->vertices.push_back(vertex);
        },
        [&](uint32_t index)
        {
            result->indices.push_back(index);
        },
        [&](uint32_t start, uint32_t count)
        {
            result->submeshes.push_back({start, count});
        });
    return result.release();
}

bg2e::geo::MeshPNUUT* createConePNUUT(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNUUT>();
    createConeBase(
        radius,
        height,
        slices,
        invertFaces,
        [&](VertexPNUT vertex)
        {
            result->vertices.push_back({vertex.position,
                                        vertex.normal,
                                        vertex.texCoord0,
                                        vertex.texCoord0,
                                        vertex.tangent});
        },
        [&](uint32_t index)
        {
            result->indices.push_back(index);
        },
        [&](uint32_t start, uint32_t count)
        {
            result->submeshes.push_back({start, count});
        });
    return result.release();
}

bg2e::geo::MeshPNUUT* createCone(float radius, float height, uint32_t slices, bool invertFaces)
{
    return createConePNUUT(radius, height, slices, invertFaces);
}

}
