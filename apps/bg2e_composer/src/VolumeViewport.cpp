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

#include "AppDelegate.hpp"
#include "workspaces/volume/ViewportOcclusion.hpp"

#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>
#include <bg2e/scene/TransformComponent.hpp>

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace bg2e_composer {

namespace {

using Event = workspaces::volume::ViewportGesture::Event;

std::shared_ptr<bg2e::scene::Node> makeVolumeAnalysisNode(bg2e::draw::Engine& engine,
    const bg2e::geobuild::EvaluatedGeometry& geometry, const glm::mat4& world)
{
    using namespace bg2e;
    constexpr auto maxIndex = std::numeric_limits<uint32_t>::max();
    if (geometry.indices.size() > maxIndex)
    {
        throw std::overflow_error("Volume analysis mesh exceeds the 32-bit index count limit");
    }
    auto mesh = std::make_shared<draw::Drawable::Mesh>();
    mesh->vertices.reserve(geometry.positions.size());
    for (const auto& position : geometry.positions)
    {
        geo::Vertex vertex{};
        vertex.position = glm::vec3(position);
        mesh->vertices.push_back(vertex);
    }
    mesh->indices.reserve(geometry.indices.size());
    for (const auto index : geometry.indices)
    {
        if (index > maxIndex || index >= geometry.positions.size())
        {
            throw std::out_of_range("Volume analysis mesh contains an invalid vertex index");
        }
        mesh->indices.push_back(static_cast<uint32_t>(index));
    }
    mesh->submeshes.push_back({0, static_cast<uint32_t>(mesh->indices.size())});

    auto drawable = std::make_shared<draw::Drawable>();
    drawable->setName("volume-view-analysis-result");
    drawable->setMesh(std::move(mesh));
    drawable->setRayTracingEnabled(false);
    drawable->load(&engine);

    auto node = std::make_shared<scene::Node>("Volume preview");
    node->addComponent(new scene::TransformComponent(world));
    node->addComponent(new scene::DrawableComponent(std::move(drawable)));
    return node;
}

}

bool AppDelegate::volumeViewAvailable(VolumeViewAction action) const
{
    const auto* draft = volumeDraft();
    if (!draft || _pendingIo || _workspaceTransition || _volume->handleDrag || _volume->gesture.active() ||
        !_stage->orbitCamera() || !_stage->camera() || !_stage->camera()->projection())
    {
        return false;
    }
    if (action == VolumeViewAction::Reset)
    {
        return true;
    }
    if (_volume->previewRevision != _volume->draftRevision)
    {
        return false;
    }
    if (action == VolumeViewAction::FrameSelection)
    {
        return draft->activeOperand && _volume->previewOperands && draft->recipe.find(*draft->activeOperand);
    }
    return _engine && _engine->device() && _volume->previewRegions &&
        !_volume->previewRegions->geometry->indices.empty();
}

void AppDelegate::changeVolumeView(VolumeViewAction action)
{
    if (!volumeViewAvailable(action))
    {
        return;
    }
    enqueueRendererUpdate(rendererGeneration(),
        [weak = weak_from_this(), epoch = _workspaceInputEpoch, action](bg2e::draw::Renderer& renderer)
    {
        const auto owner = weak.lock();
        if (!owner || owner->_workspaceInputEpoch != epoch || !owner->volumeViewAvailable(action))
        {
            return;
        }
        auto& session = *owner->_volume;
        session.viewStatus.clear();
        try
        {
            switch (action)
            {
            case VolumeViewAction::Reset:
                owner->_stage->resetCamera();
                break;
            case VolumeViewAction::FrameSelection:
            {
                const auto& previews = session.previewOperands->previews();
                const auto id = *owner->volumeDraft()->activeOperand;
                const auto preview = std::ranges::find(previews, id, &bg2e::geobuild::OperandPreview::id);
                if (preview == previews.end() || preview->positions.empty())
                {
                    return;
                }
                const glm::dmat4 world(owner->volumeWorldMatrix());
                auto min = glm::dvec3(world * glm::dvec4(preview->positions.front(), 1.0));
                auto max = min;
                for (const auto& position : preview->positions)
                {
                    const auto point = glm::dvec3(world * glm::dvec4(position, 1.0));
                    min = glm::min(min, point);
                    max = glm::max(max, point);
                }
                if (!owner->_stage->frameBounds(glm::vec3((min + max) * 0.5), glm::vec3((max - min) * 0.5)))
                {
                    session.viewStatus = "Could not frame the active primitive";
                    return;
                }
                break;
            }
            case VolumeViewAction::AnalyzeBestView:
            {
                auto& engine = *owner->_engine;
                bg2e::gpu::Device::ResourceUpdateScope resources(*engine.device());
                const auto node = makeVolumeAnalysisNode(engine, *session.previewRegions->geometry,
                    owner->volumeWorldMatrix());
                const auto samples = owner->_stage->analyzeBestView(node.get());
                const auto* best = bg2e::utils::ViewpointAnalyzer::bestSample(samples);
                if (!best || !best->analysis.visiblePixelCount)
                {
                    session.viewStatus = "Camera analysis found no visible volume geometry";
                    return;
                }
                owner->_stage->applyViewpoint(best->camera);
                session.viewStatus = "Applied the best of " + std::to_string(samples.size()) + " views";
                break;
            }
            }
        }
        catch (const std::exception& error)
        {
            session.viewStatus = error.what();
            return;
        }
        owner->sampleNavigation(false);
        owner->clearVolumeViewportHover();
        renderer.invalidateHistories();
    });
}

std::string AppDelegate::volumeViewStatus() const
{
    return volumeSessionActive() ? _volume->viewStatus : std::string{};
}

std::optional<bg2e::geobuild::PrimitiveId> AppDelegate::viewportHoveredVolumeOperand() const
{
    return volumeSessionActive() ? _volume->viewportHovered : std::nullopt;
}

bool AppDelegate::volumeMaterialTool() const
{
    return volumeSessionActive() && _volume->materialTool;
}

bool AppDelegate::volumeGroupsAvailable() const
{
    return volumeSessionActive() && !_volume->sample && !_volume->handleDrag && _volume->previewGroups &&
        _volume->previewRevision == _volume->draftRevision && !_volume->previewRegions->regions.empty();
}

std::size_t AppDelegate::selectedVolumeSurfaceCount() const
{
    return volumeGroupsAvailable() ? _volume->selectedRegions.size() : 0;
}

std::optional<std::optional<bg2e::geobuild::GroupId>> AppDelegate::volumeSelectionMaterial() const
{
    if (!selectedVolumeSurfaceCount())
    {
        return std::nullopt;
    }
    const auto& assignments = _volume->previewGroups->assignments();
    const auto material = assignments[_volume->selectedRegions.front()];
    if (std::ranges::all_of(_volume->selectedRegions, [&](auto region) { return assignments[region] == material; }))
    {
        return std::optional<std::optional<bg2e::geobuild::GroupId>>{std::in_place, material};
    }
    return std::nullopt;
}

void AppDelegate::setVolumeMaterialTool(bool material)
{
    if (volumeSessionActive() && _volume->materialTool != material && volumeGroupsAvailable())
    {
        cancelVolumeGesture();
        _volume->materialTool = material;
    }
}

void AppDelegate::clearVolumeViewportHover()
{
    if (volumeSessionActive())
    {
        if (_volume->pointer)
        {
            _volume->cycle.clear();
        }
        _volume->pointer.reset();
        _volume->hoverInput.reset();
        _volume->viewportHovered.reset();
        _volume->hoveredRegion.reset();
    }
}

void AppDelegate::cancelVolumeGesture()
{
    if (!volumeSessionActive())
    {
        return;
    }
    endVolumeHandle(true);
    _volume->gesture.cancel();
    _volume->cycle.clear();
    clearVolumeViewportHover();
    if (auto* orbit = _stage->orbitCamera())
    {
        orbit->cancelInput();
    }
    requestSceneFrame();
}

void AppDelegate::cancelVolumeInteraction()
{
    queueInput([this]
    {
        if (!volumeSessionActive())
        {
            return;
        }
        if (_volume->gesture.active() || _volume->handleDrag)
        {
            cancelVolumeGesture();
        }
        else
        {
            cancelVolume();
        }
    });
}

std::optional<bg2e::geobuild::ViewportRayInput> AppDelegate::volumeViewportInput(glm::ivec2 position)
{
    const auto* camera = _stage->camera();
    const auto* activeRenderer = renderer();
    if (!camera || !camera->projection() || !activeRenderer)
    {
        return std::nullopt;
    }
    const auto extent = activeRenderer->configuration().internalExtent;
    if (extent.isZero() || !_logicalExtent.x || !_logicalExtent.y)
    {
        return std::nullopt;
    }
    const auto viewport = camera->projection()->viewport();
    const glm::dvec2 logicalScale = glm::dvec2(_logicalExtent) / glm::dvec2(extent.width, extent.height);
    bg2e::geobuild::ViewportRayInput input;
    input.cursor = glm::dvec2(position) + 0.5;
    input.viewportOrigin = glm::dvec2(viewport.x, viewport.y) * logicalScale;
    input.viewportSize = glm::dvec2(viewport.width, viewport.height) * logicalScale;
    input.view = glm::dmat4(camera->viewMatrix());
    input.projection = glm::dmat4(camera->projectionMatrix());
    input.builderToWorld = glm::dmat4(volumeWorldMatrix());
    return input;
}

std::optional<double> AppDelegate::volumeOcclusionDistance(const bg2e::geobuild::ViewportRayInput& input)
{
    const auto* deferred = dynamic_cast<const bg2e::draw::RendererDeferred*>(renderer());
    const auto ray = bg2e::geobuild::buildViewportRay(input);
    if (!deferred || !ray)
    {
        return std::nullopt;
    }
    std::optional<double> nearest;
    for (const auto& item : deferred->queue().items())
    {
        const auto node = item.node.lock();
        if (!node || node == _volume->target || !item.drawMesh)
        {
            continue;
        }
        const auto& mesh = item.drawMesh->meshData();
        const auto bounds = item.drawMesh->uploadedBounds(item.submeshIndex);
        const auto box = bounds ? std::optional{std::pair{bounds->minimum, bounds->maximum}} : std::nullopt;
        if (const auto hit = workspaces::volume::hitOccluder(*ray, mesh, mesh.submeshes.at(item.submeshIndex),
                item.worldMatrix, nearest, box))
        {
            nearest = hit;
        }
    }
    return nearest;
}

void AppDelegate::updateVolumePointer(glm::ivec2 position, bool click, bool additive)
{
    if (_volume->pointer != position)
    {
        _volume->cycle.clear();
    }
    _volume->pointer = position;
    const auto input = volumeViewportInput(position);
    const bool fresh = _volume->previewRevision == _volume->draftRevision;
    if (!input || !fresh)
    {
        _volume->viewportHovered.reset();
        _volume->hoveredRegion.reset();
        _volume->hoverInput.reset();
        _volume->cycle.clear();
        return;
    }

    if (_volume->materialTool)
    {
        if (!click && _volume->hoverRevision == _volume->previewRevision && _volume->hoverInput &&
            workspaces::volume::sameViewport(*_volume->hoverInput, *input))
        {
            return;
        }
        _volume->hoverRevision = _volume->previewRevision;
        _volume->hoverInput = input;
        const auto hit = bg2e::geobuild::pickRegion(_volume->previewRegions, *input);
        const auto occluder = hit ? volumeOcclusionDistance(*input) : std::nullopt;
        _volume->hoveredRegion = hit && (!occluder || hit->distance <= *occluder) ?
            std::optional{hit->region} : std::nullopt;
        if (click)
        {
            auto& selection = _volume->selectedRegions;
            if (!additive)
            {
                selection.clear();
            }
            if (const auto region = _volume->hoveredRegion)
            {
                if (!std::erase(selection, *region))
                {
                    selection.push_back(*region);
                }
            }
        }
        return;
    }

    if (!click && _volume->hoverRevision == _volume->previewRevision && _volume->hoverInput &&
        workspaces::volume::sameViewport(*_volume->hoverInput, *input))
    {
        return;
    }
    if (!_volume->hoverInput || !workspaces::volume::sameViewport(*_volume->hoverInput, *input))
    {
        _volume->cycle.clear();
    }
    _volume->hoverRevision = _volume->previewRevision;
    _volume->hoverInput = input;
    auto picked = bg2e::geobuild::pickOperands(_volume->previewOperands, *input);
    if (!picked)
    {
        _volume->viewportHovered.reset();
        _volume->cycle.clear();
        return;
    }
    if (!picked->hits.empty())
    {
        if (const auto limit = volumeOcclusionDistance(*input))
        {
            std::erase_if(picked->hits, [limit](const auto& hit) { return hit.distance > *limit; });
        }
    }
    _volume->viewportHovered = picked->hits.empty() ? std::nullopt : std::optional{picked->hits.front().id};
    if (click)
    {
        if (const auto id = _volume->cycle.click(*input, *picked))
        {
            selectVolumeOperand(*id);
        }
    }
}

void AppDelegate::volumeMouseDown(int button, int x, int y)
{
    if (_volume->handleDrag || (_volume->sample && !_volume->gesture.active()))
    {
        return;
    }
    if (button == 0 && !_volume->gesture.active() && beginVolumeHandle({x, y}))
    {
        clearVolumeViewportHover();
        return;
    }
    const auto event = _volume->gesture.press(button, {x, y});
    if (event == Event::StartNavigation)
    {
        clearVolumeViewportHover();
        if (auto* orbit = _stage->orbitCamera())
        {
            orbit->mouseButtonDown(button, x, y);
        }
    }
}

void AppDelegate::volumeMouseMove(int x, int y)
{
    if (_volume->handleDrag)
    {
        moveVolumeHandle({x, y});
        return;
    }
    const auto event = _volume->gesture.move({x, y});
    if (event == Event::Hover)
    {
        updateVolumePointer({x, y}, false);
    }
    else if (event == Event::StartNavigation || event == Event::MoveNavigation)
    {
        clearVolumeViewportHover();
        if (auto* orbit = _stage->orbitCamera())
        {
            const auto button = _volume->gesture.button();
            if (event == Event::StartNavigation)
            {
                const auto origin = _volume->gesture.origin();
                orbit->mouseButtonDown(button, origin.x, origin.y);
            }
            orbit->moveCapturedButton(button, x, y);
        }
    }
}

void AppDelegate::volumeMouseUp(int button, int x, int y, bool additive)
{
    if (_volume->handleDrag)
    {
        if (button == 0)
        {
            moveVolumeHandle({x, y});
            endVolumeHandle(false);
        }
        return;
    }
    const auto event = _volume->gesture.release(button, {x, y});
    if (event == Event::Click)
    {
        updateVolumePointer({x, y}, true, additive);
    }
    else if (event == Event::EndNavigation)
    {
        if (auto* orbit = _stage->orbitCamera())
        {
            orbit->mouseButtonUp(button, x, y);
        }
    }
}

}
