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

#include <bg2e/scene/UIInteractionComponent.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/physics/SimulationDelegate.hpp>
#include <bg2e/reflection/Registration.hpp>
#include <bg2e/json/NodeReader.hpp>
#include "RigidBodyFrame.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>
#include <vector>

namespace bg2e::scene {
namespace {

using Key = app::KeyEvent::Key;

const auto lookKeys = []
{
    std::vector<Key> keys{Key::KeyLeftAlt, Key::KeyRightAlt, Key::KeyLeftShift, Key::KeyRightShift,
        Key::KeyLeftControl, Key::KeyRightControl, Key::KeyLeftSuper, Key::KeyRightSuper, Key::KeySpace};
    for (int code = Key::KeyA; code <= Key::KeyZ; ++code)
    {
        keys.push_back(static_cast<Key>(code));
    }
    for (int code = Key::Key0; code <= Key::Key9; ++code)
    {
        keys.push_back(static_cast<Key>(code));
    }
    return keys;
}();

glm::mat4 interpolate(const glm::mat4& from, const glm::mat4& to, float t)
{
    const auto a = glm::normalize(glm::quat_cast(glm::mat3(from)));
    const auto b = glm::normalize(glm::quat_cast(glm::mat3(to)));
    auto pose = glm::mat4_cast(glm::normalize(glm::slerp(a, b, t)));
    pose[3] = glm::mix(from[3], to[3], t);
    return pose;
}

reflection::TypeRegistration<UIInteractionComponent> registration([](auto& type)
{
    type.displayName("UI Interaction");
    type.template accessor<glm::vec3>("size", &UIInteractionComponent::size, &UIInteractionComponent::setSize)
        .displayName("Size").step(0.01);
    type.template accessor<float>("transitionSeconds", &UIInteractionComponent::transitionSeconds,
        &UIInteractionComponent::setTransitionSeconds).displayName("Transition (seconds)").min(0.5).step(0.05);
    auto property = type.template accessor<Key>("freeLookKey", &UIInteractionComponent::freeLookKey,
        &UIInteractionComponent::setFreeLookKey);
    property.displayName("Free look key");
    for (auto key : lookKeys)
    {
        std::string name = app::KeyEvent::keyName(key);
        if (name.starts_with("KeyLeft") || name.starts_with("KeyRight"))
        {
            name.erase(0, 3);
            name.insert(name.starts_with("Left") ? 4 : 5, " ");
        }
        property.enumValue(name, key);
    }
});

bool within(Node* node, Node* ancestor)
{
    while (node)
    {
        if (node == ancestor)
        {
            return true;
        }
        node = node->parent();
    }
    return false;
}

}

void UIInteractionComponent::setSize(glm::vec3 value)
{
    if (!std::isfinite(value.x) || !std::isfinite(value.y) || !std::isfinite(value.z) ||
        value.x <= 0 || value.y <= 0 || value.z <= 0)
    {
        std::cerr << "UI interaction size must be finite and positive\n";
        return;
    }
    _size = value;
}

void UIInteractionComponent::setTransitionSeconds(float seconds)
{
    if (!std::isfinite(seconds) || seconds < 0.5f)
    {
        std::cerr << "UI interaction transitions require at least 0.5 seconds\n";
        return;
    }
    if (_session)
    {
        _elapsed = (_elapsed / _transitionSeconds) * seconds;
    }
    _transitionSeconds = seconds;
}

void UIInteractionComponent::setFreeLookKey(Key key)
{
    if (std::ranges::find(lookKeys, key) == lookKeys.end())
    {
        std::cerr << "Unsupported UI interaction free look key\n";
        return;
    }
    if (key != _freeLookKey)
    {
        stopLooking();
        _freeLookKey = key;
    }
}

ColliderComponent::Settings UIInteractionComponent::volume() const
{
    ColliderComponent::Settings shape;
    shape.kind = Kind::Box;
    shape.size = _size;
    return shape;
}

std::shared_ptr<UIInteractionComponent> UIInteractionComponent::active(const Scene& scene)
{
    return scene._simulation ? scene._simulation->interaction().lock() : nullptr;
}

void UIInteractionComponent::onSensorEnter(std::weak_ptr<Node> other)
{
    auto* world = scene();
    auto* player = world ? world->activePlayer() : nullptr;
    auto visitor = other.lock();
    auto* domain = physicsDomain();
    if (!player || !visitor || !domain || active(*world) || !visitor->transform() ||
        !visitor->getComponent<CharacterControllerComponent>() || visitor->parent() != domain->ownerNode() ||
        !within(player->ownerNode(), visitor.get()) || within(ownerNode(), visitor.get()))
    {
        return;
    }

    const auto matrix = domain->relativeMatrix(ownerNode());
    RigidBodyComponent::Frame frame;
    if (detail::collisionFrame(matrix, frame))
    {
        return;
    }
    auto* camera = world->mainCamera();
    auto* eyes = camera->ownerNode();
    if (!eyes || !within(eyes, domain->ownerNode()))
    {
        return;
    }
    auto seat = glm::mat4_cast(frame.pose.orientation);
    seat[3] = matrix[3];
    const auto initial = domain->relativeMatrix(eyes);
    if (detail::collisionFrame(initial, frame))
    {
        return;
    }
    auto* session = world->_simulation;
    const bool captured = app::InputDelegate::relativeMouseMode() || session->captureSuspended();
    if (!session->releaseCursor() || world->_simulation != session || world->activePlayer() != player)
    {
        return;
    }
    session->_shortcuts.resetModifiers();
    _restoreCapture = captured;
    _session = session;
    _visitor = visitor;
    session->interaction() = std::static_pointer_cast<UIInteractionComponent>(shared_from_this());
    visitor->getComponent<CharacterControllerComponent>()->stop();
    _eyes = eyes->shared_from_this();
    _viewOverride = eyes == visitor.get() || !eyes->transform() || !within(eyes, visitor.get());
    _entryEyes = eyes->transform() ? eyes->transform()->matrix() : glm::mat4(1);
    _entryBody = _startBody = visitor->transform()->matrix();
    _entryView = glm::mat4_cast(frame.pose.orientation);
    _entryView[3] = initial[3];
    _view = _startView = _entryView;
    _seat = seat;
    _look = glm::vec2(0);
    _returning = false;
    _elapsed = 0;
    auto* fps = dynamic_cast<FirstPersonControllerComponent*>(player);
    _sensitivity = fps ? fps->settings().sensitivity : 0.12f;
}

void UIInteractionComponent::advance(float seconds)
{
    auto visitor = _visitor.lock();
    auto eyes = _eyes.lock();
    auto* domain = physicsDomain();
    if (!visitor || !visitor->transform() || !domain || visitor->parent() != domain->ownerNode() ||
        !eyes || !within(eyes.get(), domain->ownerNode()) || eyes->disabled())
    {
        release();
        return;
    }
    if (seconds > 0 && _elapsed < _transitionSeconds)
    {
        _elapsed = std::min(_elapsed + seconds, _transitionSeconds);
        const float t = glm::smoothstep(0.0f, _transitionSeconds, _elapsed);
        // Keep the capsule upright and at floor height. The eye pose is independent.
        auto target = glm::rotate(glm::mat4(1), std::atan2(_seat[2].x, _seat[2].z), glm::vec3(0, 1, 0));
        target[3] = _seat[3];
        target[3].y = _entryBody[3].y;
        const auto body = interpolate(_startBody, _returning ? _entryBody : target, t);
        _session->teleport(*visitor, glm::dvec3(body[3]));
        visitor->transform()->setMatrix(body);
        _view = interpolate(_startView, _returning ? _entryView : _seat, t);
        if (_returning && _elapsed >= _transitionSeconds)
        {
            visitor->transform()->setMatrix(_entryBody);
            release();
            return;
        }
    }
    updateEyes();
    if (_lookHeld && acceptsPanelInput())
    {
        keyDown(_freeLookKey);
    }
}

void UIInteractionComponent::updateEyes()
{
    auto eyes = _eyes.lock();
    auto* domain = physicsDomain();
    if (_viewOverride || !domain || !eyes || !eyes->transform() || !within(eyes->parent(), domain->ownerNode()))
    {
        return;
    }
    const auto parent = domain->relativeMatrix(eyes->parent());
    if (detail::invertibleAffine(parent))
    {
        const auto local = glm::inverse(parent) * _view;
        if (detail::invertibleAffine(local))
        {
            eyes->transform()->setMatrix(local);
        }
    }
}

void UIInteractionComponent::keyDown(const app::KeyEvent& event)
{
    if (!_session || _returning)
    {
        return;
    }
    if (event.key() == Key::KeyEscape)
    {
        stopLooking();
        auto visitor = _visitor.lock();
        if (!visitor || !visitor->transform())
        {
            release();
            return;
        }
        _startBody = visitor->transform()->matrix();
        _startView = _view;
        _elapsed = 0;
        _returning = true;
    }
    else if (event.key() == _freeLookKey)
    {
        _lookHeld = true;
        if (acceptsPanelInput())
        {
            _looking = app::InputDelegate::setRelativeMouseMode(true);
            _lookHeld = _looking;
        }
    }
}

void UIInteractionComponent::keyUp(const app::KeyEvent& event)
{
    if (event.key() == _freeLookKey)
    {
        stopLooking();
    }
}

void UIInteractionComponent::relativeMouseMove(int dx, int dy)
{
    if (!_looking)
    {
        return;
    }
    _look -= glm::vec2(dx, dy) * glm::radians(_sensitivity);
    const auto limit = glm::radians(89.0f);
    _look.y = std::clamp(_look.y, -limit, limit);
    _view = glm::rotate(glm::rotate(_seat, _look.x, glm::vec3(0, 1, 0)), _look.y, glm::vec3(1, 0, 0));
    updateEyes();
}

void UIInteractionComponent::stopLooking() noexcept
{
    _lookHeld = false;
    if (std::exchange(_looking, false) && _session)
    {
        _session->releaseCursor();
    }
}

void UIInteractionComponent::focusLost()
{
    stopLooking();
}

void UIInteractionComponent::onSensorExit(std::weak_ptr<Node> other)
{
    if (_session && other.lock() == _visitor.lock())
    {
        release();
    }
}

void UIInteractionComponent::finish(bool restore) noexcept
{
    stopLooking();
    auto* session = std::exchange(_session, nullptr);
    if (!session || session->interaction().lock().get() != this)
    {
        return;
    }
    session->interaction().reset();
    if (auto eyes = _eyes.lock(); !_viewOverride && eyes && eyes->transform())
    {
        eyes->transform()->setMatrix(_entryEyes);
    }
    _eyes.reset();
    _visitor.reset();
    if (restore && _restoreCapture && session->scene()->activePlayer())
    {
        session->captureCursor();
    }
}

void UIInteractionComponent::release() noexcept
{
    finish(true);
}

void UIInteractionComponent::simulationStopped() noexcept
{
    release();
}

void UIInteractionComponent::willRemoveFromNode(Node*)
{
    release();
}

std::shared_ptr<Component> UIInteractionComponent::clone() const
{
    auto copy = std::make_shared<UIInteractionComponent>();
    copy->_size = _size;
    copy->_transitionSeconds = _transitionSeconds;
    copy->_freeLookKey = _freeLookKey;
    copy->_priority = _priority;
    copy->_ignoreSerialization = _ignoreSerialization;
    return copy;
}

void UIInteractionComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    json::ObjectReader reader(data);
    if (!reader.isValid())
    {
        std::cerr << "Invalid UI interaction component\n";
        return;
    }
    if (auto value = reader.getGlmVec3("size"))
    {
        setSize(*value);
    }
    if (auto seconds = reader.getNumber("transitionSeconds"))
    {
        setTransitionSeconds(*seconds);
    }
    if (auto name = reader.getString("freeLookKey"))
    {
        const auto match = std::ranges::find_if(lookKeys, [&](Key key)
        {
            return *name == app::KeyEvent::keyName(key);
        });
        setFreeLookKey(match == lookKeys.end() ? Key::KeyUnknown : *match);
    }
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> UIInteractionComponent::serialize(const std::filesystem::path& base)
{
    auto data = Component::serialize(base);
    data->objectValue()["size"] = json::JSON(_size);
    data->objectValue()["transitionSeconds"] = json::JSON(_transitionSeconds);
    data->objectValue()["freeLookKey"] = json::JSON(app::KeyEvent::keyName(_freeLookKey));
    return data;
}

std::shared_ptr<json::JsonNode> UIInteractionComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

BG2E_SCENE_REGISTER_COMPONENT(UIInteractionComponent);

}
