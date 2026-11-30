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

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

namespace bg2e::geobuild {

namespace {

using Index = std::uint64_t;
using Edge = std::pair<Index, Index>;
constexpr auto noChart = std::numeric_limits<std::size_t>::max();

struct Projection {
    glm::dvec3 u;
    glm::dvec3 v;
    glm::dvec2 offset{0.0};

    glm::dvec2 project(const glm::dvec3& point) const
    {
        return glm::dvec2(glm::dot(point, u), glm::dot(point, v)) + offset;
    }
};

glm::dvec3 unit(const glm::dvec3& vector)
{
    const auto length = std::hypot(vector.x, vector.y, vector.z);
    if (length == 0.0 || !std::isfinite(length))
    {
        throw std::overflow_error("Cannot normalize a surface direction");
    }
    return vector / length;
}

int dominantAxis(const glm::dvec3& normal)
{
    const auto magnitude = glm::abs(normal);
    int axis = 0;
    for (int i = 1; i < 3; ++i)
    {
        if (magnitude[i] > magnitude[axis])
        {
            axis = i;
        }
    }
    return axis;
}

Projection projectPlane(glm::dvec3 normal)
{
    if (normal[dominantAxis(normal)] < 0.0)
    {
        normal = -normal;
    }
    const auto magnitude = glm::abs(normal);
    int referenceAxis = 0;
    for (int i = 1; i < 3; ++i)
    {
        if (magnitude[i] < magnitude[referenceAxis])
        {
            referenceAxis = i;
        }
    }
    glm::dvec3 reference(0.0);
    reference[referenceAxis] = 1.0;
    const auto u = unit(reference - normal * glm::dot(reference, normal));
    return {u, glm::cross(normal, u)};
}

bool curved(SourcePatch patch)
{
    return patch == SourcePatch::CylinderSide || patch == SourcePatch::SphereExterior;
}

struct Neighbor {
    std::size_t facet;
    Index anchor;
};

struct Facet {
    std::size_t triangle;
    int signedAxis;
    std::array<Neighbor, 3> adjacent;
    std::size_t chart = noChart;
};

struct Chart {
    Projection projection;
    std::vector<std::size_t> facets;
};

std::vector<Projection> chartProjections(const EvaluatedGeometry& mesh,
    const std::vector<glm::dvec3>& world, const std::vector<glm::dvec3>& normals, const LogicalRegion& region)
{
    std::vector<Facet> facets;
    facets.reserve(region.triangles.size());
    std::map<Edge, std::pair<std::size_t, std::size_t>> halfedges;
    for (const auto triangle : region.triangles)
    {
        const auto& normal = normals[triangle];
        const int axis = dominantAxis(normal);
        const auto facet = facets.size();
        auto& entry = facets.emplace_back(Facet{triangle, 2 * axis + (normal[axis] < 0.0),
            {{{noChart, 0}, {noChart, 0}, {noChart, 0}}}});
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            const auto a = mesh.indices[3 * triangle + corner];
            const auto b = mesh.indices[3 * triangle + (corner + 1) % 3];
            const auto [edge, inserted] = halfedges.try_emplace(std::minmax(a, b), facet, corner);
            if (!inserted)
            {
                const auto [other, otherCorner] = edge->second;
                const auto anchor = edge->first.first;
                entry.adjacent[corner] = {other, anchor};
                facets[other].adjacent[otherCorner] = {facet, anchor};
                halfedges.erase(edge);
            }
        }
    }

    std::vector<Chart> charts;
    for (std::size_t seed = 0; seed < facets.size(); ++seed)
    {
        if (facets[seed].chart != noChart)
        {
            continue;
        }
        const auto id = charts.size();
        const int axis = facets[seed].signedAxis;
        glm::dvec3 planeNormal(0.0);
        planeNormal[axis / 2] = axis % 2 == 0 ? 1.0 : -1.0;
        auto& chart = charts.emplace_back(Chart{projectPlane(planeNormal), {seed}});
        facets[seed].chart = id;
        for (std::size_t i = 0; i < chart.facets.size(); ++i)
        {
            for (const auto& neighbor : facets[chart.facets[i]].adjacent)
            {
                const auto other = neighbor.facet;
                if (other != noChart && facets[other].chart == noChart && facets[other].signedAxis == axis)
                {
                    facets[other].chart = id;
                    chart.facets.push_back(other);
                }
            }
        }
    }

    // Align each newly visited chart at one welded edge endpoint. Cycles
    // may still have seams because the projection planes differ.
    std::vector<bool> aligned(charts.size(), false);
    aligned.front() = true;
    std::vector<std::size_t> queue{0};
    for (std::size_t i = 0; i < queue.size(); ++i)
    {
        const auto& chart = charts[queue[i]];
        for (const auto facet : chart.facets)
        {
            for (const auto& [other, anchor] : facets[facet].adjacent)
            {
                if (other == noChart || aligned[facets[other].chart])
                {
                    continue;
                }
                const auto id = facets[other].chart;
                auto& projection = charts[id].projection;
                projection.offset = chart.projection.project(world[anchor]) - projection.project(world[anchor]);
                aligned[id] = true;
                queue.push_back(id);
            }
        }
    }

    std::vector<Projection> projections;
    projections.reserve(facets.size());
    for (const auto& facet : facets)
    {
        projections.push_back(charts[facet.chart].projection);
    }
    return projections;
}

float vertexFloat(double value)
{
    if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
    {
        throw std::overflow_error("Surface vertex exceeds float format");
    }
    return static_cast<float>(value);
}

using VertexKey = std::pair<Index, std::array<float, 8>>;

void bakeRegion(SurfaceVertices& result, const LogicalRegion& region, const std::vector<glm::dvec3>& world,
    const std::vector<glm::dvec3>& normals, const glm::dmat3& worldToLocal,
    std::map<VertexKey, Index>& renderVertices)
{
    const auto& mesh = *result.revision->geometry;
    const bool smooth = curved(region.source.patch);
    glm::dvec3 planeNormal(0.0);
    std::map<Index, glm::dvec3> vertexNormals;
    for (const auto triangle : region.triangles)
    {
        const auto a = mesh.indices[3 * triangle];
        const auto b = mesh.indices[3 * triangle + 1];
        const auto c = mesh.indices[3 * triangle + 2];
        const auto normal = glm::cross(mesh.positions[b] - mesh.positions[a], mesh.positions[c] - mesh.positions[a]);
        planeNormal += normal;
        if (smooth)
        {
            for (const auto index : {a, b, c})
            {
                vertexNormals.try_emplace(index, 0.0).first->second += normal;
            }
        }
    }

    const auto projections = smooth ? chartProjections(mesh, world, normals, region) :
        std::vector<Projection>{projectPlane(unit(glm::transpose(worldToLocal) * planeNormal))};
    for (std::size_t i = 0; i < region.triangles.size(); ++i)
    {
        const auto triangle = region.triangles[i];
        const auto& projection = projections[smooth ? i : 0];
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            const auto index = mesh.indices[3 * triangle + corner];
            const auto normal = unit(smooth ? vertexNormals.at(index) : planeNormal);
            const auto worldNormal = unit(glm::transpose(worldToLocal) * normal);
            // Follow increasing U on the tangent plane while holding V fixed.
            auto direction = glm::cross(projection.v, worldNormal);
            if (glm::dot(direction, projection.u) < 0.0)
            {
                direction = -direction;
            }
            if (direction == glm::dvec3(0.0))
            {
                direction = projection.u;
            }
            const auto tangent = unit(worldToLocal * direction);
            const auto projected = projection.project(world[index]);
            const glm::vec2 uv(vertexFloat(projected.x), vertexFloat(projected.y));
            const glm::vec3 n(normal);
            const glm::vec3 t(tangent);
            const auto [entry, inserted] = renderVertices.try_emplace(
                VertexKey{index, {n.x, n.y, n.z, t.x, t.y, t.z, uv.x, uv.y}}, result.vertices.size());
            if (inserted)
            {
                const auto& p = mesh.positions[index];
                result.vertices.push_back({{vertexFloat(p.x), vertexFloat(p.y), vertexFloat(p.z)}, n, uv, uv, t});
            }
            result.indices[3 * triangle + corner] = entry->second;
        }
    }
}

}

SurfaceVertices bakeSurfaceVertices(std::shared_ptr<const LogicalRegions> revision, const glm::mat4& ownerToWorld)
{
    if (!revision)
    {
        throw std::invalid_argument("Surface baking requires a logical region snapshot");
    }
    const glm::dmat4 transform(ownerToWorld);
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
        {
            if (!std::isfinite(transform[column][row]))
            {
                throw std::invalid_argument("Surface baking requires a finite transform");
            }
        }
    }

    const glm::dmat3 linear(transform);
    if (transform[0][3] != 0.0 || transform[1][3] != 0.0 || transform[2][3] != 0.0 ||
        transform[3][3] != 1.0 || glm::determinant(linear) == 0.0)
    {
        throw std::invalid_argument("Surface baking requires an invertible affine transform");
    }

    const auto worldToLocal = glm::inverse(linear);
    const auto& mesh = *revision->geometry;
    std::vector<glm::dvec3> world;
    world.reserve(mesh.positions.size());
    for (const auto& position : mesh.positions)
    {
        world.emplace_back(transform * glm::dvec4(position, 1.0));
    }
    std::vector<glm::dvec3> normals;
    normals.reserve(mesh.triangleSources.size());
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
    {
        const auto& a = mesh.positions[mesh.indices[i]];
        const auto& b = mesh.positions[mesh.indices[i + 1]];
        const auto& c = mesh.positions[mesh.indices[i + 2]];
        normals.push_back(glm::transpose(worldToLocal) * glm::cross(b - a, c - a));
    }

    SurfaceVertices result{std::move(revision), {}, std::vector<std::uint64_t>(mesh.indices.size())};
    std::map<VertexKey, Index> renderVertices;
    for (const auto& region : result.revision->regions)
    {
        bakeRegion(result, region, world, normals, worldToLocal, renderVertices);
    }
    return result;
}

}
