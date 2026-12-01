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

#pragma once

#include <bg2e/draw/pipeline/OverlayPass.hpp>
#include <bg2e/geobuild/OperandPicking.hpp>
#include <bg2e/geobuild/Groups.hpp>

#include <array>

namespace bg2e_composer::workspaces::volume {

class OperandHandles;

glm::vec4 groupPreviewColor(std::optional<bg2e::geobuild::GroupId> group);

class PreviewOverlay final : public bg2e::draw::pipeline::OverlayPass {
  public:
    explicit PreviewOverlay(std::filesystem::path shaderRoot = {});

    void initialize(bg2e::draw::Engine& engine, const bg2e::draw::pipeline::OverlayConfiguration& config) override;
    void attachScene(std::shared_ptr<bg2e::scene::Node> root) override;
    void resize(const bg2e::draw::pipeline::OverlayConfiguration& config) override;
    bool prepareFrame() override;
    void update(const bg2e::draw::pipeline::OverlayContext& context) override;
    void record(const bg2e::draw::pipeline::OverlayContext& context) override;
    void cleanup() override;

    // Call before acquiring the next frame, with producers stopped.
    void replace(const bg2e::geobuild::OperandRevision& operands, const bg2e::geobuild::EvaluatedGeometry* solid);
    void clear();
    void describe(const glm::mat4& world, std::optional<bg2e::geobuild::PrimitiveId> active,
        std::optional<bg2e::geobuild::PrimitiveId> hovered);
    void describeGroups(bool materialTool, const bg2e::geobuild::SurfaceGroups* groups,
        std::span<const bg2e::geobuild::RegionId> selected, std::optional<bg2e::geobuild::RegionId> hovered,
        const glm::mat4& view, const glm::mat4& projection);
    void setHandles(std::shared_ptr<OperandHandles> handles);
    bool ready() const;
    std::uint64_t epoch() const;

  private:
    void buildGroupMeshes(const bg2e::geobuild::LogicalRegions& regions);

    struct RegionEdge {
        std::pair<std::uint64_t, std::uint64_t> vertices;
        std::size_t triangleA, triangleB;
    };

    void updateSilhouettes(const bg2e::geobuild::LogicalRegions& regions, const glm::mat4& view,
        const glm::mat4& projection);

    struct OperandMeshes {
        bg2e::geobuild::PrimitiveId id;
        std::shared_ptr<bg2e::draw::Drawable::DrawMesh> fill;
        std::shared_ptr<bg2e::draw::Drawable::DrawMesh> contour;
    };

    bg2e::draw::Engine* _engine = nullptr;
    std::uint64_t _epoch = 0;
    bg2e::draw::pipeline::MeshOverlayPass _solidGraphics;
    bg2e::draw::pipeline::MeshOverlayPass _graphics;
    bg2e::draw::pipeline::MeshOverlayPass _boundaries;
    std::vector<OperandMeshes> _operands;
    std::shared_ptr<bg2e::draw::Drawable::DrawMesh> _solid;
    std::shared_ptr<bg2e::draw::Drawable::DrawMesh> _regionFill, _regionLines;
    std::vector<std::optional<std::uint32_t>> _lineRanges;
    std::vector<std::vector<RegionEdge>> _interiorEdges;
    std::array<std::vector<std::uint64_t>, 2> _silhouetteEdges;
    std::array<std::shared_ptr<bg2e::draw::Drawable::DrawMesh>, 2> _silhouettes;
    std::vector<glm::vec4> _regionColors;
    std::vector<bg2e::geobuild::RegionId> _selectedRegions;
    std::optional<bg2e::geobuild::RegionId> _hoveredRegion;
    bool _materialTool = false;
    std::shared_ptr<OperandHandles> _handles;
    glm::mat4 _world{1};
    std::optional<bg2e::geobuild::PrimitiveId> _active, _hovered;
};

}
