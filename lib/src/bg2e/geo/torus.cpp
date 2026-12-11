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

#include <bg2e/geo/torus.hpp>

#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace bg2e::geo {

void createTorusBase(
    float majorRadius,
    float minorRadius,
    uint32_t majorSegments,
    uint32_t minorSegments,
    bool invertFaces,
    std::function<void(VertexPNUT vertex)> vertexCallback,
    std::function<void(uint32_t index)> indexCallback,
    std::function<void(uint32_t start, uint32_t count)> submeshCallback)
{
    if (majorSegments < 3 || minorSegments < 3)
    {
        throw std::invalid_argument("Invalid torus segment counts");
    }
    if (majorRadius <= 0.0f || minorRadius <= 0.0f || minorRadius > majorRadius)
    {
        throw std::invalid_argument("Invalid torus radii: require 0 < minorRadius <= majorRadius");
    }

    // The torus lies in the XZ plane around the Y axis. majorAngle sweeps the
    // ring (u coordinate), minorAngle sweeps the tube cross-section (v).
    const float majorStep = 2.0f * std::numbers::pi_v<float> / float(majorSegments);
    const float minorStep = 2.0f * std::numbers::pi_v<float> / float(minorSegments);

    // Vertices are emitted as a (majorSegments + 1) x (minorSegments + 1) grid
    // so the seam duplicates carry independent UVs, like the sphere generator.
    for (uint32_t i = 0; i <= majorSegments; ++i)
    {
        const float majorAngle = majorStep * float(i);
        const float cosMajor = std::cos(majorAngle);
        const float sinMajor = std::sin(majorAngle);
        for (uint32_t j = 0; j <= minorSegments; ++j)
        {
            const float minorAngle = minorStep * float(j);
            const float cosMinor = std::cos(minorAngle);
            const float sinMinor = std::sin(minorAngle);

            // Ring direction (center of the tube to the surface point).
            const glm::vec3 ring{sinMajor, 0.0f, cosMajor};
            // Tube cross-section offset: outward at minorAngle 0, up at pi/2.
            const glm::vec3 normal{ring * cosMinor + glm::vec3{0.0f, sinMinor, 0.0f}};

            const glm::vec3 position{ring * (majorRadius + minorRadius * cosMinor)
                                     + glm::vec3{0.0f, minorRadius * sinMinor, 0.0f}};

            // Tangent follows the ring direction of increasing majorAngle.
            const glm::vec3 tangent{cosMajor, 0.0f, -sinMajor};

            vertexCallback({position,
                            normal,
                            {float(i) / float(majorSegments), float(j) / float(minorSegments)},
                            tangent});
        }
    }

    const auto triangle = [&](uint32_t a, uint32_t b, uint32_t c)
    {
        indexCallback(a);
        indexCallback(invertFaces ? c : b);
        indexCallback(invertFaces ? b : c);
    };

    for (uint32_t i = 0; i < majorSegments; ++i)
    {
        for (uint32_t j = 0; j < minorSegments; ++j)
        {
            const uint32_t row0 = i * (minorSegments + 1) + j;
            const uint32_t row1 = row0 + minorSegments + 1;

            triangle(row0, row1, row1 + 1);
            triangle(row0, row1 + 1, row0 + 1);
        }
    }

    submeshCallback(0, majorSegments * minorSegments * 6);
}

bg2e::geo::MeshP* createTorusP(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    auto result = std::make_unique<MeshP>();
    createTorusBase(
        majorRadius,
        minorRadius,
        majorSegments,
        minorSegments,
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

bg2e::geo::MeshPC* createTorusPC(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    auto result = std::make_unique<MeshPC>();
    createTorusBase(
        majorRadius,
        minorRadius,
        majorSegments,
        minorSegments,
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

bg2e::geo::MeshPN* createTorusPN(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    auto result = std::make_unique<MeshPN>();
    createTorusBase(
        majorRadius,
        minorRadius,
        majorSegments,
        minorSegments,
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

bg2e::geo::MeshPU* createTorusPU(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    auto result = std::make_unique<MeshPU>();
    createTorusBase(
        majorRadius,
        minorRadius,
        majorSegments,
        minorSegments,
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

bg2e::geo::MeshPNU* createTorusPNU(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    auto result = std::make_unique<MeshPNU>();
    createTorusBase(
        majorRadius,
        minorRadius,
        majorSegments,
        minorSegments,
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

bg2e::geo::MeshPNC* createTorusPNC(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    auto result = std::make_unique<MeshPNC>();
    createTorusBase(
        majorRadius,
        minorRadius,
        majorSegments,
        minorSegments,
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

bg2e::geo::MeshPNUC* createTorusPNUC(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    auto result = std::make_unique<MeshPNUC>();
    createTorusBase(
        majorRadius,
        minorRadius,
        majorSegments,
        minorSegments,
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

bg2e::geo::MeshPNUT* createTorusPNUT(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    auto result = std::make_unique<MeshPNUT>();
    createTorusBase(
        majorRadius,
        minorRadius,
        majorSegments,
        minorSegments,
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

bg2e::geo::MeshPNUUT* createTorusPNUUT(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    auto result = std::make_unique<MeshPNUUT>();
    createTorusBase(
        majorRadius,
        minorRadius,
        majorSegments,
        minorSegments,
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

bg2e::geo::MeshPNUUT* createTorus(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces)
{
    return createTorusPNUUT(majorRadius, minorRadius, majorSegments, minorSegments, invertFaces);
}

}
