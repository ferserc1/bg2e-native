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

#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace bg2e_composer {

// Only change coordinate frames. Transport of a domain is independent of
// the motion integrated inside it, even when one domain contains the other.
struct DomainTransfer {
    glm::quat rotation;
    glm::dvec3 translation;

    DomainTransfer(bg2e::scene::Node& source, bg2e::scene::Node& destination)
    {
        for (auto* node : {&source, &destination})
        {
            auto* domain = node->getComponent<bg2e::scene::PhysicsDomainComponent>();
            if (!domain || !domain->frameError().empty())
            {
                throw std::invalid_argument("Transfer requires two rigid domain frames");
            }
        }
        const auto from = source.worldMatrix();
        const auto to = destination.worldMatrix();
        const auto inverse = glm::conjugate(glm::normalize(glm::quat_cast(glm::mat3(to))));
        rotation = glm::normalize(inverse * glm::quat_cast(glm::mat3(from)));
        translation = glm::dquat(inverse) * (glm::dvec3(from[3]) - glm::dvec3(to[3]));
    }

    bg2e::physics::Pose convert(const bg2e::physics::Pose& pose) const
    {
        return {translation + glm::dquat(rotation) * pose.position, glm::normalize(rotation * pose.orientation)};
    }

    static glm::mat4 matrix(const bg2e::physics::Pose& pose, glm::vec3 scale)
    {
        const glm::vec3 position(pose.position);
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
        {
            throw std::invalid_argument("Transfer exceeds scene coordinates");
        }
        return bg2e::scene::TransformComponent::recompose(glm::mat3_cast(pose.orientation), scale, position);
    }
};

// Stored alongside the two child lists in one document command. Restore the
// exact original matrix and component membership instead of inverting a redo.
class AuthoredTransfer final {
public:
    AuthoredTransfer(std::shared_ptr<bg2e::scene::Node> owner, bg2e::scene::Node& destination)
        : _owner(std::move(owner))
    {
        auto* body = _owner->getComponent<bg2e::scene::RigidBodyComponent>();
        const DomainTransfer frames(*_owner->parent(), destination);
        const auto local = body->frame();
        if (auto* transform = _owner->transform())
        {
            _before = transform->matrix();
        }
        else
        {
            _implicit = std::make_shared<bg2e::scene::TransformComponent>();
        }
        _after = DomainTransfer::matrix(frames.convert(local.pose), local.scale);
        _original = body->settings();
        _converted = _original;
        _converted.linearVelocity = frames.rotation * _original.linearVelocity;
        _converted.angularVelocity = frames.rotation * _original.angularVelocity;
    }

    void apply(bool forward) const
    {
        auto* body = _owner->getComponent<bg2e::scene::RigidBodyComponent>();
        if (!body || (!_implicit && !_owner->transform()) ||
            (_implicit && _owner->transform() && _owner->transform() != _implicit.get()))
        {
            throw std::logic_error("Transferred components changed");
        }
        if (_implicit && forward && !_owner->transform())
        {
            _owner->addComponent(_implicit);
        }
        if (_implicit && !forward)
        {
            if (_owner->transform())
            {
                _owner->removeComponent(_implicit);
            }
        }
        else
        {
            _owner->transform()->setMatrix(forward ? _after : _before);
        }
        body->setSettings(forward ? _converted : _original);
    }

private:
    std::shared_ptr<bg2e::scene::Node> _owner;
    std::shared_ptr<bg2e::scene::TransformComponent> _implicit;
    glm::mat4 _before{1}, _after{1};
    bg2e::scene::RigidBodyComponent::Settings _original, _converted;
};

}
