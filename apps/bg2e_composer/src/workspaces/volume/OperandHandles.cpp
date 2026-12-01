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

#include "OperandHandles.hpp"
#include "ViewportOcclusion.hpp"

#include <bg2e/draw/Engine.hpp>
#include <bg2e/geo/cube.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace bg2e_composer::workspaces::volume {

using namespace bg2e;
using manipulation::GizmoComponent;
using manipulation::GizmoType;
using manipulation::TransformHandle;

namespace {

std::optional<double> hitDimensionMarker(const geobuild::ViewportRay& ray, const glm::mat4& world)
{
    // The marker is a unit box. Slabs also cover rays on a face diagonal.
    const auto inverse = glm::inverse(glm::dmat4(world));
    const auto origin = glm::dvec3(inverse * glm::dvec4(ray.worldOrigin, 1));
    const auto direction = glm::dvec3(inverse * glm::dvec4(ray.worldDirection, 0));
    double near = -std::numeric_limits<double>::infinity();
    double far = std::numeric_limits<double>::infinity();
    for (int axis = 0; axis < 3; ++axis)
    {
        if (direction[axis] == 0.0)
        {
            if (std::abs(origin[axis]) > 0.5)
            {
                return std::nullopt;
            }
            continue;
        }
        const auto bounds = std::minmax({(-0.5 - origin[axis]) / direction[axis],
            (0.5 - origin[axis]) / direction[axis]});
        near = std::max(near, bounds.first);
        far = std::min(far, bounds.second);
        if (near > far || far < 0.0)
        {
            return std::nullopt;
        }
    }
    return near >= 0.0 ? near : far;
}

}

OperandHandles::OperandHandles(draw::Engine& engine)
    : _proxy(std::make_shared<scene::Node>("Volume operand gizmo")),
      _camera(std::make_shared<scene::Node>("Volume gizmo camera")),
      _gizmo(std::make_shared<GizmoComponent>(&engine))
{
    auto root = std::make_shared<scene::Node>("Volume manipulation");
    _proxy->addComponent(std::make_shared<scene::TransformComponent>());
    _proxy->addComponent(_gizmo);
    _camera->addComponent(std::make_shared<scene::TransformComponent>());
    root->addChild(_proxy);
    root->addChild(_camera);
    _privateScene.setSceneRoot(std::move(root));
    _gizmo->setTransformVisible(true);

    gpu::Device::ResourceUpdateScope boundary(*engine.device());
    _gizmo->synchronizeResources();
    const std::unique_ptr<geo::MeshPNUUT> cube(geo::createCube(1, 1, 1));
    _marker = std::make_shared<draw::Drawable::DrawMesh>();
    // The primitive generator puts each face in its own submesh. The marker
    // is drawn as one volume, so its range must include all six faces.
    cube->submeshes = {{0, static_cast<std::uint32_t>(cube->indices.size())}};
    _marker->setMeshData(*cube);
    _marker->build(engine.device(), "volume-dimension-marker");
}

void OperandHandles::describe(const geobuild::Primitive& primitive, const glm::mat4& world,
    HandleMode mode, math::LinearSnapSettings snapping, geobuild::DimensionHandle selected)
{
    _mode = mode;
    _selected = selected;
    _gizmo->setLinearSnapSettings(snapping);
    if (mode != HandleMode::Dimensions)
    {
        using manipulation::TransformGizmoMode;
        _gizmo->setTransformMode(mode == HandleMode::Translate ?
            TransformGizmoMode::Translate : TransformGizmoMode::Rotate);
    }
    if (!transforming())
    {
        const auto frame = operandProxyFrame(primitive.localTransform, world);
        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 4; ++row)
            {
                if (!std::isfinite(frame[column][row]))
                {
                    throw std::invalid_argument("Invalid operand transform frame");
                }
            }
        }
        _proxy->transform()->setMatrix(frame);
    }
    if (mode == HandleMode::Dimensions)
    {
        for (std::size_t i = 0; i < _anchors.size(); ++i)
        {
            const auto gesture = geobuild::DimensionGesture::begin(
                primitive, static_cast<geobuild::DimensionHandle>(i), glm::dmat4(world), snapping);
            _anchors[i] = gesture ? std::optional{gesture->anchor()} : std::nullopt;
        }
    }
}

std::vector<OperandHandles::HandleDraw> OperandHandles::draws(const glm::mat4& view, const glm::mat4& projection) const
{
    std::vector<HandleDraw> result;
    if (_mode == HandleMode::Dimensions)
    {
        for (std::size_t i = 0; i < _anchors.size(); ++i)
        {
            if (!_anchors[i])
            {
                continue;
            }
            const auto handle = static_cast<geobuild::DimensionHandle>(i);
            const auto world = dimensionMarkerFrame(*_anchors[i], glm::dmat4(view), glm::dmat4(projection));
            if (!world)
            {
                continue;
            }
            const auto color = handle == _selected ? glm::vec4(1, 0.70f, 0.22f, 1) :
                glm::vec4(0.86f, 0.90f, 0.96f, 1);
            result.push_back({handle, {_marker, 0, *world, color}});
        }
        return result;
    }

    const auto resource = _gizmo->transformDrawable();
    if (!resource || !resource->isLoaded())
    {
        return result;
    }
    const auto proxy = matrix();
    const auto clip = projection * view * proxy[3];
    if (!std::isfinite(clip.w) || clip.w <= 0 || !std::isfinite(projection[1][1]) || projection[1][1] == 0.0f)
    {
        return result;
    }
    const auto frame = _gizmo->renderTransform(proxy, view, projection, GizmoType::Transform);
    glm::mat4 axes(1);
    axes[3] = proxy[3];
    const auto translation = _gizmo->worldAlignedTranslation() ?
        _gizmo->renderTransform(axes, view, projection, GizmoType::Transform) : frame;
    for (uint32_t sub = 0; sub < resource->submeshesCount(); ++sub)
    {
        const auto& name = resource->submeshName(sub);
        const auto& group = resource->submeshGroupName(sub);
        if (_gizmo->transformSubmeshVisible(name, group))
        {
            const auto handle = GizmoComponent::handleForSubmesh(name, group);
            const auto transform = _gizmo->transformHandleMatrix(frame, handle, translation) * resource->submeshTransform(sub);
            const auto color = resource->drawMaterial(sub)->materialAttributes().albedo();
            result.push_back({handle, {resource->drawMesh(), sub, transform, {color.r, color.g, color.b, 1}}});
        }
    }
    return result;
}

std::optional<OperandHandle> OperandHandles::pick(const geobuild::ViewportRayInput& input) const
{
    const auto ray = geobuild::buildViewportRay(input);
    if (!ray)
    {
        return std::nullopt;
    }
    std::optional<double> nearest;
    std::optional<OperandHandle> answer;
    for (const auto& item : draws(glm::mat4(input.view), glm::mat4(input.projection)))
    {
        const auto& mesh = item.draw.mesh->meshData();
        const auto hit = std::holds_alternative<geobuild::DimensionHandle>(item.handle) ?
            hitDimensionMarker(*ray, item.draw.world) :
            hitOccluder(*ray, mesh, mesh.submeshes[item.draw.submesh], item.draw.world, nearest);
        if (hit && (!nearest || *hit < *nearest))
        {
            nearest = hit;
            answer = item.handle;
        }
    }
    return answer;
}

void OperandHandles::append(std::vector<draw::pipeline::OverlayDraw>& result,
    const glm::mat4& view, const glm::mat4& projection) const
{
    for (auto& handle : draws(view, projection))
    {
        result.push_back(std::move(handle.draw));
    }
}

bool OperandHandles::beginTransform(TransformHandle handle, const scene::CameraComponent& camera,
    glm::ivec2 cursor, math::LinearSnapSettings snapping)
{
    auto copy = std::dynamic_pointer_cast<scene::CameraComponent>(camera.clone());
    if (_camera->camera())
    {
        _camera->removeComponent(_camera->camera()->shared_from_this());
    }
    _camera->addComponent(copy);
    _camera->transform()->setMatrix(glm::inverse(camera.viewMatrix()));
    _privateScene.setMainCamera(copy.get());
    _gizmo->setLinearSnapSettings(snapping);
    _gizmo->beginTransform(handle, cursor.x, cursor.y);
    return transforming();
}

void OperandHandles::updateTransform(glm::ivec2 cursor)
{
    _gizmo->updateTransform(&_privateScene, cursor.x, cursor.y);
}

void OperandHandles::endTransform(bool cancel)
{
    if (cancel)
    {
        _gizmo->cancelTransform();
    }
    else
    {
        _gizmo->endTransform();
    }
}

bool OperandHandles::transforming() const
{
    return _gizmo->isTransforming();
}

const glm::mat4& OperandHandles::matrix() const
{
    return _proxy->transform()->matrix();
}

void OperandHandles::restoreProxyFrame(const glm::mat4& matrix)
{
    _proxy->transform()->setMatrix(matrix);
}


}
