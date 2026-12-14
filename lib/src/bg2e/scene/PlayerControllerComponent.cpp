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

#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/app/InputDelegate.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bg2e::scene {
namespace {
CameraComponent* firstCamera(Node* node, bool& cacheable)
{
    if (!node || node->disabled())
    {
        return nullptr;
    }
    if (auto* camera = node->camera())
    {
        if (camera->projection())
        {
            return camera;
        }
        // A projection can be assigned later without a structural change.
        cacheable = false;
    }
    for (const auto& child : node->children())
    {
        if (auto* found = firstCamera(child.get(), cacheable))
        {
            return found;
        }
    }
    return nullptr;
}
}

CameraComponent* PlayerControllerComponent::camera() const
{
    auto* root = ownerNode();
    if (!root)
    {
        return nullptr;
    }
    if (_cameraRoot.lock().get() == root && _cameraRevision == root->_cameraRevision)
    {
        auto node = _cameraNode.lock();
        auto* camera = node ? node->camera() : nullptr;
        if (!camera || camera->projection())
        {
            return camera;
        }
    }
    bool cacheable = true;
    auto* result = firstCamera(root, cacheable);
    _cameraRoot = cacheable ? root->weak_from_this() : std::weak_ptr<Node>{};
    _cameraRevision = root->_cameraRevision;
    _cameraNode = result ? result->ownerNode()->weak_from_this() : std::weak_ptr<Node>{};
    return result;
}

bool PlayerControllerComponent::isActivePlayer() const
{
    auto* current = ownerNode() ? ownerNode()->scene() : nullptr;
    return current && current->activePlayer() == this;
}

std::shared_ptr<Component> PlayerControllerComponent::clone() const
{
    auto result = std::make_shared<PlayerControllerComponent>(*this);
    result->_owner = nullptr;
    return result;
}

void PlayerControllerComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> PlayerControllerComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

BG2E_SCENE_REGISTER_COMPONENT(PlayerControllerComponent);

void FirstPersonControllerComponent::simulationStarted()
{
    _keys.clear();
    if (!ownerNode() || !ownerNode()->getComponent<CharacterControllerComponent>())
    {
        throw std::invalid_argument("First Person Controller requires a character on its owner node");
    }
    _started = true;
    if (isActivePlayer())
    {
        setRelativeMouseMode(true);
    }
}

void FirstPersonControllerComponent::simulationStopped() noexcept
{
    _started = false;
    _keys.clear();
}

void FirstPersonControllerComponent::applyInput(glm::vec2 axes, glm::vec2 mouseDelta, bool jump)
{
    if (!isActivePlayer())
    {
        return;
    }
    auto* root = ownerNode();
    auto* character = root->getComponent<CharacterControllerComponent>();
    if (!character || !root->transform())
    {
        return;
    }
    const auto delta = glm::radians(_settings.sensitivity) * mouseDelta;
    auto matrix = root->transform()->matrix();
    if (delta.x != 0)
    {
        const auto yaw = std::atan2(matrix[2].x, matrix[2].z) - delta.x;
        matrix = glm::rotate(glm::translate(glm::mat4(1), glm::vec3(matrix[3])), yaw, glm::vec3(0, 1, 0));
        root->transform()->setMatrix(matrix);
    }
    if (auto* view = delta.y != 0 ? eyes() : nullptr; view && view != root && view->transform())
    {
        const auto eye = view->transform()->matrix();
        const auto limit = glm::radians(_settings.pitchLimit);
        const auto pitch = std::clamp(std::atan2(eye[1].z, eye[1].y) - delta.y, -limit, limit);
        view->transform()->setMatrix(glm::rotate(glm::translate(glm::mat4(1), glm::vec3(eye[3])),
            pitch, glm::vec3(1, 0, 0)));
    }
    axes /= std::max(1.0f, glm::length(axes));
    const auto direction = glm::mat3(matrix) * glm::vec3(axes.x, 0, axes.y) * _settings.speed;
    character->setDesiredVelocity({direction.x, direction.z});
    if (jump)
    {
        character->jump();
    }
}

void FirstPersonControllerComponent::updateMovement(bool jump, glm::vec2 mouseDelta)
{
    using Key = app::KeyEvent;
    applyInput({_keys.contains(Key::KeyD) - float(_keys.contains(Key::KeyA)),
        _keys.contains(Key::KeyS) - float(_keys.contains(Key::KeyW))}, mouseDelta, jump);
}

void FirstPersonControllerComponent::keyDown(const app::KeyEvent& event)
{
    if (!isActivePlayer() || !app::InputDelegate::relativeMouseMode())
    {
        return;
    }
    using Key = app::KeyEvent;
    const auto jump = _settings.jumpKey == JumpKey::Space ? Key::KeySpace :
        _settings.jumpKey == JumpKey::E ? Key::KeyE : Key::KeyJ;
    const auto key = event.key();
    if ((key == Key::KeyW || key == Key::KeyA || key == Key::KeyS || key == Key::KeyD || key == jump) &&
        _keys.insert(key).second)
    {
        updateMovement(key == jump);
    }
}

void FirstPersonControllerComponent::keyUp(const app::KeyEvent& event)
{
    if (_keys.erase(event.key()) && isActivePlayer())
    {
        updateMovement(false);
    }
}

void FirstPersonControllerComponent::relativeMouseMove(int dx, int dy)
{
    if (isActivePlayer() && app::InputDelegate::relativeMouseMode())
    {
        updateMovement(false, glm::vec2(dx, dy));
    }
}

void FirstPersonControllerComponent::activated()
{
    // Initial selection precedes component startup. Only a later player switch
    // should request capture here.
    if (_started)
    {
        setRelativeMouseMode(true);
    }
}

void FirstPersonControllerComponent::deactivated() noexcept
{
    clearMovement();
}

void FirstPersonControllerComponent::clearMovement() noexcept
{
    _keys.clear();
    if (ownerNode())
    {
        if (auto* character = ownerNode()->getComponent<CharacterControllerComponent>())
        {
            character->stop();
        }
    }
}

void FirstPersonControllerComponent::focusLost()
{
    mouseCaptureLost();
}

void FirstPersonControllerComponent::mouseCaptureLost() noexcept
{
    if (isActivePlayer())
    {
        clearMovement();
    }
}

}
