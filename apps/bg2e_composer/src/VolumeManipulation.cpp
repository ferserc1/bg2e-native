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

#include <bg2e/scene/OrbitCameraComponent.hpp>

namespace bg2e_composer {

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;
using namespace workspaces::volume;

glm::ivec2 gizmoCursor(const ViewportRayInput& input, const scene::CameraComponent& camera)
{
    const auto viewport = camera.projection()->viewport();
    return glm::ivec2((input.cursor - input.viewportOrigin) / input.viewportSize *
        glm::dvec2(viewport.width, viewport.height));
}

}

workspaces::volume::HandleMode AppDelegate::volumeHandleMode() const
{
    return volumeSessionActive() ? _volume->handleMode : workspaces::volume::HandleMode::Translate;
}

bool AppDelegate::volumeHandleModeAvailable() const
{
    return volumeSessionActive() && !_pendingIo && !_workspaceTransition && !_volume->materialTool &&
        !_volume->handleDrag && !_volume->gesture.active();
}

void AppDelegate::requestVolumeHandleMode(workspaces::volume::HandleMode mode)
{
    queueInput([this, mode]
    {
        if (volumeHandleModeAvailable())
        {
            setVolumeHandleMode(mode);
        }
    });
}

void AppDelegate::setVolumeHandleMode(workspaces::volume::HandleMode mode)
{
    if (volumeSessionActive() && _volume->handleMode != mode)
    {
        cancelVolumeGesture();
        _volume->handleMode = mode;
        if (_volume->handles)
        {
            describeVolumeHandles();
        }
    }
}

bg2e::geobuild::DimensionHandle AppDelegate::volumeDimensionHandle() const
{
    return volumeSessionActive() ? _volume->dimensionHandle : bg2e::geobuild::DimensionHandle::PositiveX;
}

void AppDelegate::selectVolumeDimensionHandle(bg2e::geobuild::DimensionHandle handle)
{
    if (volumeSessionActive() && !_volume->handleDrag)
    {
        _volume->dimensionHandle = handle;
        requestSceneFrame();
    }
}

void AppDelegate::describeVolumeHandles()
{
    const auto* draft = volumeDraft();
    const auto* operand = draft && draft->activeOperand ? draft->recipe.find(*draft->activeOperand) : nullptr;
    if (!operand || _volume->materialTool)
    {
        _volumeOverlay->setHandles({});
        return;
    }
    try
    {
        if (!_volume->handles)
        {
            _volume->handles = std::make_shared<OperandHandles>(*_engine);
        }
        _volume->handles->describe(operand->primitive, volumeWorldMatrix(), _volume->handleMode,
            _snappingPreferences.settings(), _volume->dimensionHandle);
        _volumeOverlay->setHandles(_volume->handles);
    }
    catch (const std::exception& error)
    {
        endVolumeHandle(true);
        _volumeOverlay->setHandles({});
        _volume->handles.reset();
        _volume->previewStatus = std::string("Volume handles unavailable: ") + error.what();
    }
}

bool AppDelegate::beginVolumeHandle(glm::ivec2 position)
{
    if (_volume->materialTool || !_volume->handles)
    {
        return false;
    }
    const auto* draft = volumeDraft();
    const auto* operand = draft && draft->activeOperand ? draft->recipe.find(*draft->activeOperand) : nullptr;
    const auto input = volumeViewportInput(position);
    if (!operand || !input)
    {
        return false;
    }
    const auto target = _volume->handles->pick(*input);
    if (!target)
    {
        return false;
    }

    const auto world = volumeWorldMatrix();
    const auto initial = operand->primitive.localTransform;
    VolumeHandleDrag drag{operand->id, initial, initial, _volume->handles->matrix(),
        world, glm::inverse(glm::dmat4(world)), position, *input};
    if (const auto* handle = std::get_if<DimensionHandle>(&*target))
    {
        _volume->dimensionHandle = *handle;
        drag.dimension = DimensionGesture::begin(operand->primitive, *handle,
            glm::dmat4(world), _snappingPreferences.settings());
        if (!drag.dimension)
        {
            return false;
        }
        if (const auto ray = buildViewportRay(*input))
        {
            drag.dimensionStart = dimensionAxisParameter(drag.dimension->anchor(), *ray);
        }
    }
    else
    {
        auto* camera = _stage->camera();
        if (!camera || !_volume->handles->beginTransform(std::get<manipulation::TransformHandle>(*target),
            *camera, gizmoCursor(*input, *camera), _snappingPreferences.settings()))
        {
            return false;
        }
    }

    if (auto* orbit = _stage->orbitCamera())
    {
        orbit->cancelInput();
    }
    _volume->handleDrag = std::move(drag);
    requestSceneFrame();
    return true;
}

void AppDelegate::moveVolumeHandle(glm::ivec2 position)
{
    if (!_volume->handleDrag)
    {
        return;
    }
    auto& drag = *_volume->handleDrag;
    if (volumeWorldMatrix() != drag.builderWorld)
    {
        endVolumeHandle(true);
        return;
    }
    auto input = volumeViewportInput(position);
    if (!input)
    {
        endVolumeHandle(true);
        return;
    }
    auto comparable = *input;
    comparable.cursor = drag.viewAtPress.cursor;
    if (!sameViewport(comparable, drag.viewAtPress))
    {
        endVolumeHandle(true);
        return;
    }
    // Captured dragging can leave the viewport. Preserve the same projection
    // for in-bounds samples and clamp outside samples to the last pixel center.
    const auto inset = glm::min(glm::dvec2(0.5), input->viewportSize * 0.5);
    input->cursor = glm::clamp(input->cursor, input->viewportOrigin + inset,
        input->viewportOrigin + input->viewportSize - inset);
    std::optional<glm::mat4> result;
    if (position == drag.pointerStart)
    {
        result = drag.initial;
        if (!drag.dimension)
        {
            _volume->handles->restoreProxyFrame(drag.proxy);
        }
    }
    else if (drag.dimension)
    {
        if (const auto ray = buildViewportRay(*input); ray && drag.dimensionStart)
        {
            if (const auto sample = dimensionAxisParameter(drag.dimension->anchor(), *ray))
            {
                result = drag.dimension->drag(*sample - *drag.dimensionStart);
            }
        }
    }
    else if (const auto* camera = _stage->camera())
    {
        _volume->handles->updateTransform(gizmoCursor(*input, *camera));
        result = applyOperandProxyMotion(drag.initial, drag.worldToBuilder, drag.builderWorld,
            drag.proxy, _volume->handles->matrix());
    }

    if (result && *result != drag.latest && editVolumeTransform(ui::EditPhase::Update, drag.operand, *result))
    {
        drag.latest = *result;
    }
}

void AppDelegate::endVolumeHandle(bool cancel)
{
    if (!_volume || !_volume->handleDrag)
    {
        return;
    }
    const auto drag = std::exchange(_volume->handleDrag, std::nullopt);
    _volume->handles->endTransform(cancel);
    editVolumeTransform(cancel ? ui::EditPhase::Cancel : ui::EditPhase::Commit, drag->operand, drag->latest);
    requestSceneFrame();
}

}
