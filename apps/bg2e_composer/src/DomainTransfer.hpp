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

#include <bg2e/physics/DomainTransfer.hpp>

namespace bg2e_composer {
using bg2e::physics::DomainTransfer;

// Stored alongside the two child lists in one document command. Restore the
// exact original matrix and component membership instead of inverting a redo.
class AuthoredTransfer final {
public:
    AuthoredTransfer(std::shared_ptr<bg2e::scene::Node> owner, bg2e::scene::Node& destination)
        : _owner(std::move(owner))
    {
        auto* body = _owner->getComponent<bg2e::scene::RigidBodyComponent>();
        auto* targetDomain = destination.physicsDomain();
        const DomainTransfer frames(*_owner->physicsDomainNode(), *targetDomain->ownerNode());
        const auto local = body->frame();
        if (auto* transform = _owner->transform())
        {
            _before = transform->matrix();
        }
        else
        {
            _implicit = std::make_shared<bg2e::scene::TransformComponent>();
        }
        _after = glm::affineInverse(targetDomain->relativeMatrix(&destination)) *
            DomainTransfer::matrix(frames.convert(local.pose), local.scale);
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
