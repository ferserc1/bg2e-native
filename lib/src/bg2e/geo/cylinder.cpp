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

#include <bg2e/geo/cylinder.hpp>

#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace bg2e::geo {

void createCylinderBase(
    float radius,
    float height,
    uint32_t slices,
    bool invertFaces,
    std::function<void(VertexPNUT vertex)> vertexCallback,
    std::function<void(uint32_t index)> indexCallback,
    std::function<void(uint32_t start, uint32_t count)> submeshCallback)
{
    if (slices < 3 || slices > std::numeric_limits<uint32_t>::max() / 12)
    {
        throw std::invalid_argument("Invalid cylinder slice count");
    }

    const float halfHeight = height / 2.0f;
    const float angleStep = 2.0f * std::numbers::pi_v<float> / float(slices);
    const auto triangle = [&](uint32_t a, uint32_t b, uint32_t c)
    {
        indexCallback(a);
        indexCallback(invertFaces ? c : b);
        indexCallback(invertFaces ? b : c);
    };

    const uint32_t capIndexCount = slices * 3;
    const auto cap = [&](uint32_t center, uint32_t firstIndex, float direction)
    {
        const float y = direction * halfHeight;
        const glm::vec3 normal{0.0f, direction, 0.0f};
        const glm::vec3 tangent{1.0f, 0.0f, 0.0f};
        vertexCallback({{0.0f, y, 0.0f}, normal, {0.5f, 0.5f}, tangent});
        for (uint32_t i = 0; i < slices; ++i)
        {
            const float angle = direction * angleStep * float(i);
            const float x = std::sin(angle);
            const float z = std::cos(angle);
            vertexCallback({{x * radius, y, z * radius}, normal,
                            {0.5f + 0.5f * x, 0.5f - 0.5f * z}, tangent});
            triangle(center, center + 1 + i, center + 1 + (i + 1) % slices);
        }
        submeshCallback(firstIndex, capIndexCount);
    };
    cap(0, 0, 1.0f);
    cap(slices + 1, capIndexCount, -1.0f);

    const uint32_t bodyStart = 2 * (slices + 1);
    for (uint32_t i = 0; i <= slices; ++i)
    {
        const float angle = (i == slices) ? 0.0f : angleStep * float(i);
        const float x = std::sin(angle);
        const float z = std::cos(angle);
        const float u = float(i) / float(slices);
        const glm::vec3 normal{x, 0.0f, z};
        const glm::vec3 tangent{z, 0.0f, -x};
        vertexCallback({{x * radius, halfHeight, z * radius}, normal, {u, 0.0f}, tangent});
        vertexCallback({{x * radius, -halfHeight, z * radius}, normal, {u, 1.0f}, tangent});
    }
    for (uint32_t i = 0; i < slices; ++i)
    {
        const uint32_t top = bodyStart + 2 * i;
        triangle(top, top + 1, top + 3);
        triangle(top, top + 3, top + 2);
    }
    submeshCallback(2 * capIndexCount, slices * 6);
}

bg2e::geo::MeshP* createCylinderP(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshP>();
    createCylinderBase(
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

bg2e::geo::MeshPC* createCylinderPC(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPC>();
    createCylinderBase(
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

bg2e::geo::MeshPN* createCylinderPN(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPN>();
    createCylinderBase(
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

bg2e::geo::MeshPU* createCylinderPU(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPU>();
    createCylinderBase(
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

bg2e::geo::MeshPNU* createCylinderPNU(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNU>();
    createCylinderBase(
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

bg2e::geo::MeshPNC* createCylinderPNC(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNC>();
    createCylinderBase(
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

bg2e::geo::MeshPNUC* createCylinderPNUC(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNUC>();
    createCylinderBase(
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

bg2e::geo::MeshPNUT* createCylinderPNUT(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNUT>();
    createCylinderBase(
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

bg2e::geo::MeshPNUUT* createCylinderPNUUT(float radius, float height, uint32_t slices, bool invertFaces)
{
    auto result = std::make_unique<MeshPNUUT>();
    createCylinderBase(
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

bg2e::geo::MeshPNUUT* createCylinder(float radius, float height, uint32_t slices, bool invertFaces)
{
    return createCylinderPNUUT(radius, height, slices, invertFaces);
}

}
