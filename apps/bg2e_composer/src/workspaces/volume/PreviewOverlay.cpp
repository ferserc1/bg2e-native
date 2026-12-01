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

#include "PreviewOverlay.hpp"
#include "OperandHandles.hpp"

#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/RenderQueue.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

namespace bg2e_composer::workspaces::volume {

namespace {

using namespace bg2e;
using DrawMesh = draw::Drawable::DrawMesh;

std::shared_ptr<DrawMesh> upload(gpu::Device* device, const std::vector<glm::dvec3>& positions,
    const std::vector<std::uint64_t>& indices, const std::string& name,
    std::vector<geo::Submesh> ranges = {})
{
    if (indices.empty())
    {
        return {};
    }
    if (indices.size() > std::numeric_limits<std::uint32_t>::max() ||
        positions.size() > std::numeric_limits<std::uint32_t>::max())
    {
        throw std::length_error("Volume preview exceeds the renderer index range");
    }
    auto mesh = std::make_shared<DrawMesh>();
    auto& data = mesh->meshData();
    data.vertices.reserve(positions.size());
    for (const auto& position : positions)
    {
        if (!glm::all(glm::lessThanEqual(glm::abs(position), glm::dvec3(std::numeric_limits<float>::max()))))
        {
            throw std::overflow_error("Volume preview position exceeds the vertex format");
        }
        geo::Vertex vertex{};
        vertex.position = glm::vec3(position);
        data.vertices.push_back(vertex);
    }
    data.indices.assign(indices.begin(), indices.end());
    if (ranges.empty())
    {
        ranges.push_back({0, static_cast<std::uint32_t>(indices.size())});
    }
    data.submeshes = std::move(ranges);
    mesh->build(device, name);
    return mesh;
}

std::vector<std::uint64_t> contour(const geobuild::OperandPreview& operand)
{
    using Edge = std::pair<std::uint64_t, std::uint64_t>;
    std::map<Edge, glm::dvec3> normals;
    std::vector<std::uint64_t> result;
    for (std::size_t i = 0; i < operand.indices.size(); i += 3)
    {
        const auto a = operand.indices[i];
        const auto b = operand.indices[i + 1];
        const auto c = operand.indices[i + 2];
        const auto normal = glm::normalize(glm::cross(
            operand.positions[b] - operand.positions[a], operand.positions[c] - operand.positions[a]));
        for (const Edge& edge : {Edge(std::minmax(a, b)), Edge(std::minmax(b, c)), Edge(std::minmax(c, a))})
        {
            const auto [entry, added] = normals.try_emplace(edge, normal);
            if (!added)
            {
                // Skip interior diagonals of coplanar patches.
                if (glm::dot(entry->second, normal) < 1.0 - 1e-8)
                {
                    result.insert(result.end(), {edge.first, edge.second});
                }
                normals.erase(entry);
            }
        }
    }
    for (const auto& [edge, normal] : normals)
    {
        result.insert(result.end(), {edge.first, edge.second});
    }
    return result;
}

}

glm::vec4 groupPreviewColor(std::optional<geobuild::GroupId> group)
{
    constexpr std::array<glm::vec4, 12> palette{{
        {0.83f, 0.56f, 0.58f, 1.0f}, {0.51f, 0.72f, 0.83f, 1.0f},
        {0.53f, 0.73f, 0.58f, 1.0f}, {0.79f, 0.65f, 0.45f, 1.0f},
        {0.71f, 0.62f, 0.82f, 1.0f}, {0.48f, 0.74f, 0.70f, 1.0f},
        {0.83f, 0.65f, 0.53f, 1.0f}, {0.63f, 0.68f, 0.85f, 1.0f},
        {0.74f, 0.75f, 0.49f, 1.0f}, {0.80f, 0.57f, 0.73f, 1.0f},
        {0.53f, 0.68f, 0.65f, 1.0f}, {0.73f, 0.67f, 0.63f, 1.0f}
    }};
    return group ? palette[(*group - 1) % palette.size()] : glm::vec4(0.52f, 0.54f, 0.57f, 1.0f);
}

PreviewOverlay::PreviewOverlay(std::filesystem::path shaderRoot)
    : _solidGraphics({.shaderRoot = shaderRoot, .highlightShader = "draw/volume_preview/normal",
          .highlightLines = false, .highlightDepthTest = true, .highlightBlend = false}),
      _graphics({.shaderRoot = shaderRoot, .highlightLines = false, .highlightDepthTest = true}),
      _boundaries({.shaderRoot = std::move(shaderRoot), .highlightDepthTest = true})
{
}

void PreviewOverlay::initialize(draw::Engine& engine, const draw::pipeline::OverlayConfiguration& config)
{
    _solidGraphics.initialize(engine, config);
    _graphics.initialize(engine, config);
    _boundaries.initialize(engine, config);
    _engine = &engine;
    ++_epoch;
}

void PreviewOverlay::attachScene(std::shared_ptr<scene::Node>)
{
    clear();
    _handles.reset();
    ++_epoch;
}

void PreviewOverlay::resize(const draw::pipeline::OverlayConfiguration& config)
{
    _solidGraphics.resize(config);
    _graphics.resize(config);
    _boundaries.resize(config);
}

bool PreviewOverlay::prepareFrame()
{
    return false;
}

void PreviewOverlay::update(const draw::pipeline::OverlayContext&)
{
}

void PreviewOverlay::replace(const geobuild::OperandRevision& operands, const geobuild::EvaluatedGeometry* solid)
{
    if (!_engine)
    {
        throw std::logic_error("Volume preview overlay is unavailable");
    }
    gpu::Device::ResourceUpdateScope boundary(*_engine->device());
    std::vector<OperandMeshes> meshes;
    meshes.reserve(operands.previews().size());
    for (const auto& operand : operands.previews())
    {
        const auto name = "volume-preview-operand-" + std::to_string(operand.id);
        meshes.push_back({operand.id, upload(_engine->device(), operand.positions, operand.indices, name + "-fill"),
            upload(_engine->device(), operand.positions, contour(operand), name + "-contour")});
    }
    auto result = solid ? upload(_engine->device(), solid->positions, solid->indices, "volume-preview-result") : nullptr;
    _regionFill.reset();
    _regionLines.reset();
    _silhouetteEdges = {};
    _silhouettes = {};
    _solid = std::move(result);
    _operands.swap(meshes);
}

void PreviewOverlay::clear()
{
    _solid.reset();
    _operands.clear();
    _regionFill.reset();
    _regionLines.reset();
    _silhouetteEdges = {};
    _silhouettes = {};
    _lineRanges.clear();
    _interiorEdges.clear();
    _regionColors.clear();
    _selectedRegions.clear();
    _hoveredRegion.reset();
    _materialTool = false;
}

void PreviewOverlay::describe(const glm::mat4& world, std::optional<geobuild::PrimitiveId> active,
    std::optional<geobuild::PrimitiveId> hovered)
{
    _world = world;
    _active = active;
    _hovered = hovered;
}

void PreviewOverlay::buildGroupMeshes(const geobuild::LogicalRegions& regions)
{
    const auto& geometry = *regions.geometry;
    if (geometry.indices.size() > std::numeric_limits<std::uint32_t>::max())
    {
        throw std::length_error("Volume group preview exceeds the renderer index range");
    }
    std::vector<std::uint64_t> fill, lines;
    fill.reserve(geometry.indices.size());
    std::vector<geo::Submesh> fillRanges, lineRanges;
    std::vector<std::optional<std::uint32_t>> lineByRegion;
    std::vector<std::vector<RegionEdge>> interiorEdges;
    interiorEdges.reserve(regions.regions.size());
    for (const auto& region : regions.regions)
    {
        using Edge = std::pair<std::uint64_t, std::uint64_t>;
        std::map<Edge, std::size_t> edges;
        auto& interior = interiorEdges.emplace_back();
        const auto first = fill.size();
        for (const auto triangle : region.triangles)
        {
            const auto a = geometry.indices[triangle * 3];
            const auto b = geometry.indices[triangle * 3 + 1];
            const auto c = geometry.indices[triangle * 3 + 2];
            fill.insert(fill.end(), {a, b, c});
            for (const Edge& edge : {Edge(std::minmax(a, b)), Edge(std::minmax(b, c)), Edge(std::minmax(c, a))})
            {
                const auto [other, added] = edges.try_emplace(edge, triangle);
                if (!added)
                {
                    interior.push_back({edge, other->second, triangle});
                    edges.erase(other);
                }
            }
        }
        fillRanges.push_back({static_cast<std::uint32_t>(first), static_cast<std::uint32_t>(fill.size() - first)});
        const auto lineStart = lines.size();
        for (const auto& [edge, triangle] : edges)
        {
            lines.insert(lines.end(), {edge.first, edge.second});
        }
        if (lines.size() == lineStart)
        {
            lineByRegion.push_back(std::nullopt);
        }
        else
        {
            if (lines.size() > std::numeric_limits<std::uint32_t>::max())
            {
                throw std::length_error("Volume group boundaries exceed the renderer index range");
            }
            lineByRegion.push_back(static_cast<std::uint32_t>(lineRanges.size()));
            lineRanges.push_back({static_cast<std::uint32_t>(lineStart), static_cast<std::uint32_t>(lines.size() - lineStart)});
        }
    }
    gpu::Device::ResourceUpdateScope boundary(*_engine->device());
    auto fillMesh = upload(_engine->device(), geometry.positions, fill, "volume-group-fills", std::move(fillRanges));
    auto lineMesh = upload(_engine->device(), geometry.positions, lines, "volume-group-boundaries", std::move(lineRanges));
    _regionFill = std::move(fillMesh);
    _regionLines = std::move(lineMesh);
    _lineRanges = std::move(lineByRegion);
    _interiorEdges = std::move(interiorEdges);
}

void PreviewOverlay::describeGroups(bool materialTool, const geobuild::SurfaceGroups* groups,
    std::span<const geobuild::RegionId> selected, std::optional<geobuild::RegionId> hovered,
    const glm::mat4& view, const glm::mat4& projection)
{
    _materialTool = materialTool;
    _regionColors.clear();
    if (!materialTool || !groups || groups->assignments().empty())
    {
        return;
    }
    if (!_regionFill)
    {
        buildGroupMeshes(groups->revision());
    }
    std::ranges::transform(groups->assignments(), std::back_inserter(_regionColors), groupPreviewColor);
    _selectedRegions.assign(selected.begin(), selected.end());
    _hoveredRegion = hovered;
    updateSilhouettes(groups->revision(), view, projection);
}

void PreviewOverlay::updateSilhouettes(const geobuild::LogicalRegions& regions, const glm::mat4& view,
    const glm::mat4& projection)
{
    const auto cameraInLocal = glm::inverse(glm::dmat4(view) * glm::dmat4(_world));
    const bool perspective = projection[3][3] == 0.0f;
    const auto& geometry = *regions.geometry;
    const auto facing = [&](std::size_t triangle)
    {
        const auto a = geometry.positions[geometry.indices[3 * triangle]];
        const auto b = geometry.positions[geometry.indices[3 * triangle + 1]];
        const auto c = geometry.positions[geometry.indices[3 * triangle + 2]];
        const auto toEye = perspective ? glm::dvec3(cameraInLocal[3]) - a : glm::dvec3(cameraInLocal[2]);
        return glm::dot(glm::cross(b - a, c - a), toEye) > 0.0;
    };
    std::array<std::vector<std::uint64_t>, 2> edges;
    for (std::size_t region = 0; region < regions.regions.size(); ++region)
    {
        const bool selected = std::ranges::find(_selectedRegions, region) != _selectedRegions.end();
        if (!selected && _hoveredRegion != region)
        {
            continue;
        }
        auto& list = edges[selected ? 1 : 0];
        for (const auto& edge : _interiorEdges[region])
        {
            if (facing(edge.triangleA) != facing(edge.triangleB))
            {
                list.insert(list.end(), {edge.vertices.first, edge.vertices.second});
            }
        }
    }
    if (edges == _silhouetteEdges)
    {
        return;
    }

    gpu::Device::ResourceUpdateScope boundary(*_engine->device());
    for (std::size_t i = 0; i < edges.size(); ++i)
    {
        if (edges[i] == _silhouetteEdges[i])
        {
            continue;
        }
        std::vector<glm::dvec3> positions;
        std::vector<std::uint64_t> indices;
        positions.reserve(edges[i].size());
        indices.reserve(edges[i].size());
        for (const auto vertex : edges[i])
        {
            indices.push_back(positions.size());
            positions.push_back(geometry.positions[vertex]);
        }
        _silhouettes[i] = upload(_engine->device(), positions, indices,
            i == 0 ? "volume-group-hovered-silhouette" : "volume-group-selected-silhouette");
        _silhouetteEdges[i] = std::move(edges[i]);
    }
}

void PreviewOverlay::setHandles(std::shared_ptr<OperandHandles> handles)
{
    _handles = std::move(handles);
}

bool PreviewOverlay::ready() const
{
    return _engine != nullptr;
}

std::uint64_t PreviewOverlay::epoch() const
{
    return _epoch;
}

void PreviewOverlay::record(const draw::pipeline::OverlayContext& context)
{
    draw::pipeline::OverlayDrawList solid, draws, boundaries;
    if (_solid || !_operands.empty())
    {
        for (const auto& item : context.queue.items())
        {
            draws.occluders.push_back({item.drawMesh, item.submeshIndex, item.worldMatrix, {1, 1, 1, 1}});
        }
        if (_solid)
        {
            draws.occluders.push_back({_solid, 0, _world, {1, 1, 1, 1}});
            if (!_materialTool)
            {
                solid.occluders = draws.occluders;
                solid.highlights.push_back({_solid, 0, _world});
            }
            else if (_regionColors.empty())
            {
                draws.highlights.push_back({_solid, 0, _world, groupPreviewColor(std::nullopt)});
            }
        }
        if (_materialTool && !_regionColors.empty())
        {
            boundaries.occluders = draws.occluders;
            std::array<std::vector<draw::pipeline::OverlayDraw>, 2> emphasized;
            const std::array outlineColors{glm::vec4(0.98f, 0.98f, 1.0f, 1.0f),
                glm::vec4(1.0f, 0.94f, 0.05f, 1.0f)};
            for (std::size_t region = 0; region < _regionColors.size(); ++region)
            {
                const bool selected = std::ranges::find(_selectedRegions, region) != _selectedRegions.end();
                const bool hovered = _hoveredRegion == region;
                const auto index = selected ? 1 : 0;
                const auto outline = selected || hovered ? outlineColors[index] : glm::vec4(0.16f, 0.19f, 0.23f, 0.78f);
                draws.highlights.push_back({_regionFill, static_cast<std::uint32_t>(region), _world, _regionColors[region]});
                if (const auto range = _lineRanges[region])
                {
                    auto& list = selected || hovered ? emphasized[index] : boundaries.highlights;
                    list.push_back({_regionLines, *range, _world, outline});
                }
            }
            for (std::size_t i = 0; i < emphasized.size(); ++i)
            {
                boundaries.highlights.insert(boundaries.highlights.end(), emphasized[i].begin(), emphasized[i].end());
                if (_silhouettes[i])
                {
                    boundaries.highlights.push_back({_silhouettes[i], 0, _world, outlineColors[i]});
                }
            }
        }
        if (!_materialTool)
        {
            for (const auto& item : _operands)
            {
                const bool active = item.id == _active;
                const bool hovered = item.id == _hovered;
                if (!active && !hovered)
                {
                    draws.highlights.push_back({item.fill, 0, _world, {0.58f, 0.72f, 0.78f, 0.045f}});
                }
                if (item.contour)
                {
                    const auto color = active ? glm::vec4(1.0f, 0.68f, 0.23f, 1.0f) :
                        hovered ? glm::vec4(0.39f, 0.86f, 1.0f, 0.94f) : glm::vec4(0.66f, 0.76f, 0.80f, 0.30f);
                    draws.typeGizmos.push_back({item.contour, 0, _world, color});
                }
            }
        }
    }
    if (_handles && !_materialTool)
    {
        _handles->append(draws.transformGizmos, context.view, context.projection);
    }
    // Empty draws also retire this frame slot's previous preview geometry.
    _solidGraphics.record(context, solid);
    _graphics.record(context, draws);
    _boundaries.record(context, boundaries);
}

void PreviewOverlay::cleanup()
{
    _boundaries.cleanup();
    _graphics.cleanup();
    _solidGraphics.cleanup();
    _handles.reset();
    clear();
    _engine = nullptr;
}

}
