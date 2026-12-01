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

#include "OperandManipulation.hpp"

#include <bg2e/draw/pipeline/OverlayPass.hpp>
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <bg2e/scene/Scene.hpp>

#include <variant>

namespace bg2e_composer::workspaces::volume {

enum class HandleMode { Translate, Rotate, Dimensions };
using OperandHandle = std::variant<bg2e::manipulation::TransformHandle, bg2e::geobuild::DimensionHandle>;

class OperandHandles {
  public:
    explicit OperandHandles(bg2e::draw::Engine& engine);

    void describe(const bg2e::geobuild::Primitive& primitive, const glm::mat4& world,
        HandleMode mode, bg2e::math::LinearSnapSettings snapping,
        bg2e::geobuild::DimensionHandle selected);

    std::optional<OperandHandle> pick(const bg2e::geobuild::ViewportRayInput& input) const;
    void append(std::vector<bg2e::draw::pipeline::OverlayDraw>& draws,
        const glm::mat4& view, const glm::mat4& projection) const;

    bool beginTransform(bg2e::manipulation::TransformHandle handle, const bg2e::scene::CameraComponent& camera,
        glm::ivec2 cursor, bg2e::math::LinearSnapSettings snapping);
    void updateTransform(glm::ivec2 cursor);
    void endTransform(bool cancel);
    bool transforming() const;
    const glm::mat4& matrix() const;
    void restoreProxyFrame(const glm::mat4& matrix);

  private:
    struct HandleDraw {
        OperandHandle handle;
        bg2e::draw::pipeline::OverlayDraw draw;
    };
    std::vector<HandleDraw> draws(const glm::mat4& view, const glm::mat4& projection) const;

    bg2e::scene::Scene _privateScene;
    std::shared_ptr<bg2e::scene::Node> _proxy, _camera;
    std::shared_ptr<bg2e::manipulation::GizmoComponent> _gizmo;
    std::shared_ptr<bg2e::draw::Drawable::DrawMesh> _marker;
    std::array<std::optional<bg2e::geobuild::DimensionAnchor>, 6> _anchors;
    HandleMode _mode = HandleMode::Translate;
    bg2e::geobuild::DimensionHandle _selected = bg2e::geobuild::DimensionHandle::PositiveX;
};

}
