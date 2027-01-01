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

namespace bg2e::scene {
namespace {

reflection::TypeRegistration<UIInteractionComponent> registration([](auto& type)
{
    type.displayName("UI Interaction");
    type.template accessor<glm::vec3>("size", &UIInteractionComponent::size, &UIInteractionComponent::setSize)
        .displayName("Size").step(0.01);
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
    // Character positions are feet in domain coordinates. Keep the body upright.
    const glm::vec3 feet(matrix * glm::vec4(0, -0.5f * _size.y, 0, 1));
    if (!std::isfinite(feet.x) || !std::isfinite(feet.y) || !std::isfinite(feet.z))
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
    session->teleport(*visitor, glm::dvec3(feet));

    const auto back = glm::normalize(glm::vec3(matrix[2]));
    const float yaw = std::atan2(back.x, back.z);
    const auto heading = glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0));
    visitor->transform()->setMatrix(glm::translate(glm::mat4(1), feet) * heading);

    auto* camera = player->camera();
    auto* eyes = camera ? camera->ownerNode() : nullptr;
    if (eyes && eyes != visitor.get() && eyes->transform() && within(eyes, visitor.get()))
    {
        float pitch = std::asin(std::clamp(-back.y, -1.0f, 1.0f));
        if (auto* fps = dynamic_cast<FirstPersonControllerComponent*>(player))
        {
            const float limit = glm::radians(fps->settings().pitchLimit);
            pitch = std::clamp(pitch, -limit, limit);
        }
        const auto parent = domain->relativeMatrix(eyes->parent());
        if (!detail::collisionFrame(parent, frame))
        {
            const auto view = glm::rotate(heading, pitch, glm::vec3(1, 0, 0));
            auto local = glm::mat4_cast(glm::inverse(frame.pose.orientation)) * view;
            local[3] = eyes->transform()->matrix()[3];
            eyes->transform()->setMatrix(local);
        }
    }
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
    auto* session = std::exchange(_session, nullptr);
    if (!session || session->interaction().lock().get() != this)
    {
        return;
    }
    session->interaction().reset();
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
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> UIInteractionComponent::serialize(const std::filesystem::path& base)
{
    auto data = Component::serialize(base);
    data->objectValue()["size"] = json::JSON(_size);
    return data;
}

std::shared_ptr<json::JsonNode> UIInteractionComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

BG2E_SCENE_REGISTER_COMPONENT(UIInteractionComponent);

}
