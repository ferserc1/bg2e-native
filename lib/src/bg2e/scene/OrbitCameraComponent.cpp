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

#include <bg2e/scene/OrbitCameraComponent.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/app/Mouse.hpp>
#include <bg2e/math/tools.hpp>
#include <bg2e/geo/AABoundingBox.hpp>
#include <algorithm>
#include <cmath>

namespace bg2e::scene {

std::shared_ptr<Component> OrbitCameraComponent::clone() const
{
    auto copy = std::make_shared<OrbitCameraComponent>(*this);
    copy->_owner = nullptr;
    copy->_mouseButtonPressed = false;
    copy->_keys = {};
    if (copy->_isFlying)
    {
        copy->_distance = copy->_savedDistance;
        copy->_isFlying = false;
    }
    copy->synchronizeMouseTargets();
    return copy;
}

void OrbitCameraComponent::deserialize(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& /* basePath */)
{
    deserializeCommon(jsonData);
    json::ObjectReader reader(jsonData);
    if (!reader.isValid())
    {
        return;
    }

    auto readButtons = [](const json::ObjectReader& source, auto& buttons)
    {
        buttons.left = source.getBool("left").value_or(false);
        buttons.middle = source.getBool("middle").value_or(false);
        buttons.right = source.getBool("right").value_or(false);
    };

    if (auto buttons = reader.getObject("rotateButtons"))
    {
        readButtons(*buttons, _rotationButtons);
    }
    if (auto buttons = reader.getObject("panButtons"))
    {
        readButtons(*buttons, _panButtons);
    }
    else if (auto legacy = reader.getObject("panButtonsButtons"))
    {
        readButtons(*legacy, _panButtons);
    }
    if (auto buttons = reader.getObject("zoomButtons"))
    {
        readButtons(*buttons, _zoomButtons);
    }

    if (auto value = reader.getGlmVec2("rotation"))
    {
        _rotation = *value;
    }
    if (auto value = reader.getGlmVec3("center"))
    {
        _center = *value;
    }
    if (auto value = reader.getNumber("distance"))
    {
        _distance = *value;
    }
    if (auto value = reader.getNumber("rotationSpeed"))
    {
        _rotationSpeed = *value;
    }
    if (auto value = reader.getNumber("wheelSpeed"))
    {
        _wheelSpeed = *value;
    }
    if (auto value = reader.getNumber("minFocus"))
    {
        _minFocus = *value;
    }
    if (auto value = reader.getNumber("minPitch"))
    {
        _minPitch = *value;
    }
    if (auto value = reader.getNumber("maxPitch"))
    {
        _maxPitch = *value;
    }
    if (auto value = reader.getNumber("minDistance"))
    {
        _minDistance = *value;
    }
    if (auto value = reader.getNumber("maxDistance"))
    {
        _maxDistance = *value;
    }
    if (auto value = reader.getNumber("maxX"))
    {
        _maxX = *value;
    }
    if (auto value = reader.getNumber("minX"))
    {
        _minX = *value;
    }
    if (auto value = reader.getNumber("maxY"))
    {
        _maxY = *value;
    }
    if (auto value = reader.getNumber("minY"))
    {
        _minY = *value;
    }
    if (auto value = reader.getNumber("maxZ"))
    {
        _maxZ = *value;
    }
    if (auto value = reader.getNumber("minZ"))
    {
        _minZ = *value;
    }
    if (auto value = reader.getNumber("displacementSpeed"))
    {
        _displacementSpeed = *value;
    }
    if (auto value = reader.getNumber("movementSpeedScale"))
    {
        setMovementSpeedScale(*value);
    }
    if (auto value = reader.getNumber("mouseSmoothingTime"))
    {
        setMouseSmoothingTime(*value);
    }
    if (auto value = reader.getBool("enabled"))
    {
        _enabled = *value;
    }
    synchronizeMouseTargets();
}

std::shared_ptr<json::JsonNode> OrbitCameraComponent::serialize(const std::filesystem::path& basePath)
{
    using namespace bg2e::json;
    auto compData = Component::serialize(basePath);
    JsonObject& obj = compData->objectValue();

    obj["rotateButtons"] = JSON(JsonObject{
        {"left", JSON(_rotationButtons.left)},
        {"middle", JSON(_rotationButtons.middle)},
        {"right", JSON(_rotationButtons.right)}});

    obj["panButtonsButtons"] = JSON(JsonObject{
        {"left", JSON(_panButtons.left)},
        {"middle", JSON(_panButtons.middle)},
        {"right", JSON(_panButtons.right)}});

    obj["zoomButtons"] = JSON(JsonObject{
        {"left", JSON(_zoomButtons.left)},
        {"middle", JSON(_zoomButtons.middle)},
        {"right", JSON(_zoomButtons.right)}});

    obj["rotation"] = JSON(_rotation);
    obj["distance"] = JSON(_distance);
    obj["center"] = JSON(_center);
    obj["rotationSpeed"] = JSON(_rotationSpeed);
    obj["wheelSpeed"] = JSON(_wheelSpeed);
    obj["minFocus"] = JSON(_minFocus);
    obj["minPitch"] = JSON(_minPitch);
    obj["maxPitch"] = JSON(_maxPitch);
    obj["minDistance"] = JSON(_minDistance);
    obj["maxDistance"] = JSON(_maxDistance);
    obj["maxX"] = JSON(_maxX);
    obj["minX"] = JSON(_minX);
    obj["maxY"] = JSON(_maxY);
    obj["minY"] = JSON(_minY);
    obj["maxZ"] = JSON(_maxZ);
    obj["minZ"] = JSON(_minZ);
    obj["displacementSpeed"] = JSON(_displacementSpeed);
    obj["movementSpeedScale"] = JSON(_movementSpeedScale);
    obj["mouseSmoothingTime"] = JSON(_mouseSmoothingTime);
    obj["enabled"] = JSON(_enabled);

    return compData;
}

void OrbitCameraComponent::resizeViewport(const math::Viewport& vp)
{
    _viewportWidth = static_cast<uint32_t>(vp.width);
    _viewportHeight = static_cast<uint32_t>(vp.height);
}

namespace {
bool controlsView(Node* owner)
{
    auto* scene = owner ? owner->scene() : nullptr;
    if (!scene)
    {
        return true;
    }
    for (auto* node = scene->mainCamera()->ownerNode(); node; node = node->parent())
    {
        if (owner == node)
        {
            return true;
        }
    }
    return false;
}
}

void OrbitCameraComponent::update(float delta)
{
    if (!controlsView(ownerNode()))
    {
        cancelInput();
        return;
    }
    auto transform = ownerNode()->transform();

    if (transform && _enabled)
    {
        delta = std::isfinite(delta) ? std::max(delta, 0.0f) : 0.0f;
        clampMouseTargets();
        const float alpha = _mouseSmoothingTime > 0.0f
            ? -std::expm1(-delta / _mouseSmoothingTime) : 1.0f;
        // Interpolate the remaining displacement so an already-reached target
        // stays bit-exact. Weighted endpoint sums can drift even when both
        // endpoints are equal, falsely marking an idle editor camera as edited.
        _rotation += (_targetRotation - _rotation) * alpha;
        _center += (_targetCenter - _center) * alpha;
        _distance += (_targetDistance - _distance) * alpha;

        auto pitch = _rotation.x > _minPitch ? _rotation.x : _minPitch;
        pitch = pitch < _maxPitch ? pitch : _maxPitch;
        _rotation.x = pitch;

        // The minimum distance is only restricted if not the minimum float value
        if (_minDistance != std::numeric_limits<float>::min())
        {
            _distance = _distance > std::numeric_limits<float>::epsilon() ? _distance : std::numeric_limits<float>::epsilon();
        }
        _distance = _distance < _maxDistance ? _distance : _maxDistance;

        if (_mouseButtonPressed || _keys.space)
        {
            math::BasisVectors basis(transform->matrix(), true);

            glm::vec3 displacement(0.0f);

            if (_keys.w)
            {
                displacement += basis.forward;
            }
            if (_keys.s)
            {
                displacement -= basis.forward;
            }
            if (_keys.a)
            {
                displacement -= basis.right;
            }
            if (_keys.d)
            {
                displacement += basis.right;
            }
            if (_keys.e)
            {
                displacement += glm::vec3(0.0f, 1.0f, 0.0f);
            }
            if (_keys.q)
            {
                displacement -= glm::vec3(0.0f, 1.0f, 0.0f);
            }

            if (glm::length(displacement) > 0.0f)
            {
                displacement = glm::normalize(displacement) * _displacementSpeed * 60.0f * _movementSpeedScale * delta;
                _center += displacement;
                _targetCenter += displacement;
                clampMouseTargets();
            }
        }

        if (_center.x < _minX)
        {
            _center.x = _minX;
        }
        else if (_center.x > _maxX)
        {
            _center.x = _maxX;
        }

        if (_center.y < _minY)
        {
            _center.y = _minY;
        }
        else if (_center.y > _maxY)
        {
            _center.y = _maxY;
        }

        if (_center.z < _minZ)
        {
            _center.z = _minZ;
        }
        else if (_center.z > _maxZ)
        {
            _center.z = _maxZ;
        }

        transform->setMatrix(glm::mat4{1.0f});

        transform->translate(_center);

        transform->rotate(glm::radians(_rotation.y), 0.0f, 1.0f, 0.0f);
        transform->rotate(glm::radians(pitch), -1.0f, 0.0f, 0.0f);

        transform->translate(0.0f, 0.0f, _distance);
    }
}

void OrbitCameraComponent::mouseButtonDown(int /*button*/, int x, int y)
{
    if (!_enabled || !controlsView(ownerNode()))
    {
        return;
    }
    _mouseButtonPressed = true;
    _lastPos = {static_cast<float>(x), static_cast<float>(y)};
}

void OrbitCameraComponent::mouseButtonUp(int /*button*/, int /*x*/, int /*y*/)
{
    if (!_enabled || !controlsView(ownerNode()))
    {
        return;
    }
    _mouseButtonPressed = false;
}

void OrbitCameraComponent::mouseMove(int x, int y)
{
    movePointer(x, y, getOrbitAction());
}

void OrbitCameraComponent::moveCapturedButton(int button, int x, int y)
{
    const auto matches = [button](const MouseButtons& buttons)
    {
        return (button == 0) == buttons.left && (button == 1) == buttons.middle &&
            (button == 2) == buttons.right;
    };
    auto action = OrbitAction::None;
    if (matches(_rotationButtons))
    {
        action = OrbitAction::Rotate;
    }
    else if (matches(_panButtons))
    {
        action = OrbitAction::Pan;
    }
    else if (matches(_zoomButtons))
    {
        action = OrbitAction::Zoom;
    }
    movePointer(x, y, action);
}

void OrbitCameraComponent::movePointer(int x, int y, OrbitAction action)
{
    if (!_enabled || !controlsView(ownerNode()))
    {
        return;
    }
    if (!_mouseButtonPressed)
    {
        return;
    }
    auto transform = ownerNode()->transform();

    if (transform && _enabled)
    {
        glm::vec2 delta = {
            _lastPos.y - static_cast<float>(y),
            _lastPos.x - static_cast<float>(x)};
        _lastPos = {static_cast<float>(x), static_cast<float>(y)};
        auto orientation = glm::rotate(glm::mat4{1.0f}, glm::radians(_targetRotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
        orientation = glm::rotate(orientation, glm::radians(_targetRotation.x), glm::vec3(-1.0f, 0.0f, 0.0f));
        auto basis = math::BasisVectors(orientation, true);

        switch (action)
        {
        case OrbitAction::Rotate:
            delta.x = delta.x * -1;
            _targetRotation += delta * (_rotationSpeed * 2.5f);
            break;
        case OrbitAction::Pan:
        {
            auto speedFactor = std::abs((std::log(_targetDistance) + 2.0f)) * 0.01f * _panSpeed;
            if (!std::isfinite(speedFactor))
            {
                speedFactor = 0.01f;
            }
            auto up = basis.up * -delta.x * speedFactor;
            auto right = basis.right * delta.y * speedFactor;

            _targetCenter += up + right;
            break;
        }
        case OrbitAction::Zoom:
        {
            // Exponential scaling composes equally for split or coalesced events.
            _targetDistance *= std::exp(delta.x * 0.005f * _panSpeed);
            break;
        }
        case OrbitAction::None:
            break;
        }
        clampMouseTargets();
    }
}

void OrbitCameraComponent::mouseWheel(int /*deltaX*/, int deltaY)
{
    if (!_enabled || !controlsView(ownerNode()))
    {
        return;
    }
    _targetDistance += deltaY * 0.1f * std::clamp(_targetDistance, 0.1f, 5.0f) * _wheelSpeed;
    clampMouseTargets();
}

void OrbitCameraComponent::keyDown(const app::KeyEvent& event)
{
    if (!_enabled || !controlsView(ownerNode()))
    {
        return;
    }

    bool wasAnyKeyPressed = _keys.w || _keys.a || _keys.s || _keys.d || _keys.q || _keys.e || _keys.space;

    switch (event.key())
    {
    case app::KeyEvent::KeyW:
        _keys.w = true;
        break;
    case app::KeyEvent::KeyA:
        _keys.a = true;
        break;
    case app::KeyEvent::KeyS:
        _keys.s = true;
        break;
    case app::KeyEvent::KeyD:
        _keys.d = true;
        break;
    case app::KeyEvent::KeyQ:
        _keys.q = true;
        break;
    case app::KeyEvent::KeyE:
        _keys.e = true;
        break;
    case app::KeyEvent::KeySpace:
        _keys.space = true;
        break;
    default:
        break;
    }

    const bool anyKeyPressed = _keys.w || _keys.a || _keys.s || _keys.d || _keys.q || _keys.e || _keys.space;
    if (!wasAnyKeyPressed && anyKeyPressed && !_isFlying)
    {
        _isFlying = true;
        _savedDistance = _distance;

        auto rotMatrix = glm::rotate(glm::mat4{1.0f}, glm::radians(_rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
        rotMatrix = glm::rotate(rotMatrix, glm::radians(_rotation.x), glm::vec3(-1.0f, 0.0f, 0.0f));
        auto forward = glm::vec3(rotMatrix * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f));

        _center += forward * (_distance - _flightDistance);
        _distance = _flightDistance;
        synchronizeMouseTargets();
    }
}

void OrbitCameraComponent::keyUp(const app::KeyEvent& event)
{
    switch (event.key())
    {
    case app::KeyEvent::KeyW:
        _keys.w = false;
        break;
    case app::KeyEvent::KeyA:
        _keys.a = false;
        break;
    case app::KeyEvent::KeyS:
        _keys.s = false;
        break;
    case app::KeyEvent::KeyD:
        _keys.d = false;
        break;
    case app::KeyEvent::KeyQ:
        _keys.q = false;
        break;
    case app::KeyEvent::KeyE:
        _keys.e = false;
        break;
    case app::KeyEvent::KeySpace:
        _keys.space = false;
        break;
    default:
        break;
    }

    bool anyKeyPressed = _keys.w || _keys.a || _keys.s || _keys.d || _keys.q || _keys.e || _keys.space;

    if (!anyKeyPressed && _isFlying)
    {
        _isFlying = false;

        if (_savedDistance != _distance)
        {
            auto rotMatrix = glm::rotate(glm::mat4{1.0f}, glm::radians(_rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
            rotMatrix = glm::rotate(rotMatrix, glm::radians(_rotation.x), glm::vec3(-1.0f, 0.0f, 0.0f));
            auto forward = glm::vec3(rotMatrix * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f));

            _center += forward * (_flightDistance - _savedDistance);
            _distance = _savedDistance;
            synchronizeMouseTargets();
        }
    }
}

void OrbitCameraComponent::cancelInput()
{
    _keys = {};
    _mouseButtonPressed = false;
    keyUp(app::KeyEvent(app::KeyEvent::KeyW));
    synchronizeMouseTargets();
}


void OrbitCameraComponent::reset()
{
    _rotation = _initialRotation;
    _distance = _initialDistance;
    _center = _initialCenter;
    synchronizeMouseTargets();
}

void OrbitCameraComponent::centerOnTarget(bg2e::scene::Node* target)
{
    if (!target)
    {
        reset();
    }
    else
    {
        _distance = _initialDistance;
        if (const auto* component = target->drawableRender())
        {
            if (const auto mesh = component->geometry())
            {
                geo::AABoundingBox<geo::MeshPNUUT> bbox(*mesh);
                if (bbox.isValid())
                {
                    _distance = std::max({bbox.max().x, bbox.max().y, bbox.max().z}) * 2.0f;
                }
            }
        }

        _rotation.x = 45.0f;
        _rotation.y = 45.0f;
        _center = target->worldPosition();
        synchronizeMouseTargets();
    }
}

void OrbitCameraComponent::synchronizeMouseTargets()
{
    _targetRotation = _rotation;
    _targetCenter = _center;
    _targetDistance = _distance;
}

void OrbitCameraComponent::clampMouseTargets()
{
    _targetRotation.x = std::clamp(_targetRotation.x, _minPitch, _maxPitch);
    if (_minDistance != std::numeric_limits<float>::min())
    {
        _targetDistance = std::max(_targetDistance, std::numeric_limits<float>::epsilon());
    }
    _targetDistance = std::min(_targetDistance, _maxDistance);
    _targetCenter.x = std::clamp(_targetCenter.x, _minX, _maxX);
    _targetCenter.y = std::clamp(_targetCenter.y, _minY, _maxY);
    _targetCenter.z = std::clamp(_targetCenter.z, _minZ, _maxZ);
}

OrbitCameraComponent::OrbitAction OrbitCameraComponent::getOrbitAction()
{
    if (matchMouseState(_rotationButtons))
    {
        return OrbitAction::Rotate;
    }
    else if (matchMouseState(_panButtons))
    {
        return OrbitAction::Pan;
    }
    else if (matchMouseState(_zoomButtons))
    {
        return OrbitAction::Zoom;
    }
    return OrbitAction::None;
}

std::shared_ptr<json::JsonNode> OrbitCameraComponent::serializeReferences(const std::filesystem::path& basePath)
{
    return OrbitCameraComponent::serialize(basePath);
}

BG2E_SCENE_REGISTER_COMPONENT(OrbitCameraComponent);

}
