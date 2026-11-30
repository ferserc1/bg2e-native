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
#include <bg2e/scene/OrbitCameraComponent.hpp>

#include <algorithm>

namespace bg2e_composer {

namespace {

using Event = workspaces::volume::ViewportGesture::Event;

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
