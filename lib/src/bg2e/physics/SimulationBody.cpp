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

#include "SimulationBody.hpp"
#include "../scene/RigidBodyFrame.hpp"
#include <bg2e/physics/DomainTransfer.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace bg2e::physics {
namespace {

using namespace bg2e;

uint64_t geometryRevision(scene::Node& node)
{
    if (auto* instance = node.drawableInstance())
    {
        return instance->resourceHandle().geometryRevision();
    }
    auto resource = node.drawableRender()->drawable();
    return resource ? resource->geometryVersion() : 0;
}

// Normalizing a published rotation may shift the recovered column lengths
// by a few ulps. Do not rebuild an unchanged compound every time it rotates.
bool sameLinearMap(const glm::mat4& a, const glm::mat4& b)
{
    for (int i = 0; i < 3; ++i)
    {
        const auto tolerance = 1e-5f * glm::length(a[i]);
        if (!(glm::length(a[i] - b[i]) <= tolerance))
        {
            return false;
        }
    }
    return true;
}

}

SimulationBody::SimulationBody(bg2e::physics::World& world, std::shared_ptr<bg2e::scene::Node> owner)
    : _world(&world), _owner(std::move(owner))
{
    if (_owner->getComponent<RigidBody>() && !_owner->transform())
    {
        // Publish the simulated pose through an explicit transform.
        _owner->addComponent(new bg2e::scene::TransformComponent());
    }
}

SimulationBody::~SimulationBody()
{
    if (_world->contains(_handle))
    {
        _world->destroyBody(_handle);
    }
}

void SimulationBody::removePieces(scene::Node& root, const Runtime& runtime)
{
    const auto removing = [&](const Piece& piece)
    {
        for (auto* node = piece.collider->ownerNode(); node; node = node->parent())
        {
            if (node == &root)
            {
                return true;
            }
        }
        return false;
    };
    if (std::ranges::none_of(_pieces, removing))
    {
        return;
    }
    auto retained = _pieces;
    std::erase_if(retained, removing);
    retained.swap(_pieces);
    _piecesChanged = true;
    try
    {
        prepare(runtime);
    }
    catch (...)
    {
        retained.swap(_pieces);
        _piecesChanged = false;
        throw;
    }
}

void SimulationBody::addPiece(std::shared_ptr<Collider> collider)
{
    _pieces.emplace_back().collider = std::move(collider);
}

bool SimulationBody::Piece::sourceChanged() const
{
    if (!part.shape || settings != collider->settings())
    {
        return true;
    }
    if (!collider->usesMesh() || collider->bakedSurface())
    {
        return false;
    }
    auto& node = *collider->ownerNode();
    auto* source = node.drawableRender();
    if (!source || geometry != source->geometry() || revision != geometryRevision(node) ||
        submeshes.size() != source->submeshesCount())
    {
        return true;
    }
    for (uint32_t i = 0; i < submeshes.size(); ++i)
    {
        if (submeshes[i] != source->submeshTransform(i))
        {
            return true;
        }
    }
    return false;
}

bool SimulationBody::Piece::changed() const
{
    if (sourceChanged())
    {
        return true;
    }
    const auto current = collider->relativeMatrix();
    const float tolerance = 1e-5f * glm::length(glm::vec3(matrix[3]));
    return !sameLinearMap(matrix, current) || !(glm::length(matrix[3] - current[3]) <= tolerance);
}

bool SimulationBody::Piece::reposition(bg2e::physics::World& world, bg2e::physics::BodyHandle handle)
{
    if (sourceChanged())
    {
        return false;
    }
    const auto current = collider->relativeMatrix();
    if (current == matrix)
    {
        return true;
    }
    // A rigid change of an ancestor preserves even a previously baked mesh.
    // Scale, shear and changes of handedness need new geometry.
    auto pose = part.localPose;
    if (glm::mat3(current) != glm::mat3(matrix))
    {
        const auto rotation = glm::mat3(current) * glm::inverse(glm::mat3(matrix));
        const auto gram = glm::transpose(rotation) * rotation;
        if (!(glm::determinant(rotation) > 0) || !sameLinearMap(glm::mat4(1), glm::mat4(gram)))
        {
            return false;
        }
        pose.orientation = glm::normalize(glm::quat_cast(rotation) * pose.orientation);
    }
    pose.position = glm::dvec3(current[3]);
    world.setPose(handle, pose);
    part.localPose = pose;
    matrix = current;
    return true;
}

void SimulationBody::Piece::build(const bg2e::physics::Runtime& runtime)
{
    settings = collider->settings();
    matrix = collider->relativeMatrix();
    part = collider->buildPart(runtime);
    submeshes.clear();
    geometry.reset();
    if (collider->usesMesh() && !collider->bakedSurface())
    {
        auto& node = *collider->ownerNode();
        auto* source = node.drawableRender();
        geometry = source->geometry();
        revision = geometryRevision(node);
        for (uint32_t i = 0; i < source->submeshesCount(); ++i)
        {
            submeshes.push_back(source->submeshTransform(i));
        }
    }
}

void SimulationBody::prepare(const bg2e::physics::Runtime& runtime)
{
    using namespace bg2e::physics;
    if (_pieces.empty())
    {
        throw std::invalid_argument("No enabled colliders on rigid body " + _owner->name());
    }
    auto* rigid = _owner->getComponent<RigidBody>();
    const bool live = _world->contains(_handle);
    if (!rigid && live && _pieces.front().reposition(*_world, _handle))
    {
        return;
    }
    RigidBody::Frame frame;
    if (rigid)
    {
        if (const auto* error = scene::detail::rigidBodyFrame(_owner.get(), frame))
        {
            if (live)
            {
                if (!_invalidFrame)
                {
                    std::cerr << "Rigid body '" << _owner->name() << "': " << error << '\n';
                }
                _invalidFrame = true;
                return;
            }
            // Initial registration uses the existing public validation contract.
            rigid->frame();
        }
        _invalidFrame = false;
        // Layer edits affect trigger delivery only, including for sleeping bodies.
        _settings.triggerMask = rigid->settings().triggerMask;
    }
    const bool rebuild = _piecesChanged || !live || !rigid || _settings != rigid->settings() ||
        std::ranges::any_of(_pieces, [](const Piece& piece)
        {
            return piece.changed();
        });
    if (rebuild)
    {
        // Stage every changed part before replacing the native body. Reusing the
        // untouched shape references keeps large hulls out of scalar-only edits.
        auto pieces = _pieces;
        for (auto& piece : pieces)
        {
            if (!rigid || piece.changed())
            {
                piece.build(runtime);
            }
        }
        BodySettings settings;
        bool sleeping = false;
        glm::vec3 scale(1);
        if (rigid)
        {
            scale = frame.scale;
            settings = rigid->bodySettings();
            settings.pose = frame.pose;
            Compound compound;
            for (const auto& piece : pieces)
            {
                compound.push_back(piece.part);
            }
            settings.shape = runtime.createShape(std::move(compound));
            if (live && _settings.mode == RigidBody::Mode::Dynamic && settings.motion == Motion::Dynamic)
            {
                const auto previous = _world->state(_handle);
                settings.pose = previous.pose;
                settings.linearVelocity = previous.linearVelocity;
                settings.angularVelocity = previous.angularVelocity;
                sleeping = !previous.active && settings.allowSleep;
            }
        }
        else
        {
            const auto& piece = pieces.front();
            settings.shape = piece.part.shape;
            settings.pose = piece.part.localPose;
            settings.friction = piece.settings.friction;
            settings.restitution = piece.settings.restitution;
        }
        auto candidate = _world->createBody(settings);
        if (sleeping)
        {
            _world->setAwake(candidate, false);
        }
        if (live)
        {
            _world->destroyBody(_handle);
        }
        _handle = candidate;
        _pieces.swap(pieces);
        _piecesChanged = false;
        _scale = scale;
        if (rigid)
        {
            _settings = rigid->settings();
        }
    }
    if (rigid && _settings.mode == RigidBody::Mode::Kinematic)
    {
        _world->setKinematicTarget(_handle, frame.pose);
    }
}

void SimulationBody::transfer(bg2e::physics::World& destination, std::shared_ptr<bg2e::scene::Node> parent)
{
    using Node = bg2e::scene::Node;
    auto* rigid = _owner->getComponent<RigidBody>();
    if (!rigid || !_owner->parent() || !parent || &destination == _world)
    {
        throw std::invalid_argument("Choose a rigid body and a different domain");
    }
    auto source = _owner->parent()->shared_from_this();
    auto* transform = _owner->transform();
    if (!transform)
    {
        throw std::invalid_argument("Missing simulated body transform");
    }
    DomainTransfer frame(*_owner->physicsDomainNode(), *parent);
    const auto state = _world->state(_handle);
    auto settings = rigid->bodySettings();
    settings.shape = _world->shape(_handle);
    settings.pose = frame.convert(state.pose);
    settings.linearVelocity = frame.rotation * state.linearVelocity;
    settings.angularVelocity = frame.rotation * state.angularVelocity;
    const auto local = DomainTransfer::matrix(settings.pose, _scale);
    Node::ChildList before{source, source->children()};
    Node::ChildList after{parent, parent->children()};
    std::erase(before.children, _owner);
    after.children.push_back(_owner);

    const auto candidate = destination.createBody(settings);
    try
    {
        // The source contacts no longer exist. Keep the new dynamic body
        // awake until the destination solver has evaluated its support.
        // Allocation, validation and cycle detection precede atomic placement.
        std::vector<Node::ChildList> lists;
        lists.reserve(2);
        lists.push_back(std::move(before));
        lists.push_back(std::move(after));
        Node::setChildLists(std::move(lists));
    }
    catch (...)
    {
        destination.destroyBody(candidate);
        throw;
    }
    transform->setMatrix(local);
    _travel = frame.rotation * _travel;
    _world->destroyBody(_handle);
    _world = &destination;
    _handle = candidate;
}

void SimulationBody::drivePlatform()
{
    drivePlatform({2, 0, 0});
}

void SimulationBody::drivePlatform(glm::vec3 travel)
{
    if (!_owner->getComponent<RigidBody>() || _settings.mode != RigidBody::Mode::Kinematic)
    {
        throw std::invalid_argument("Choose a kinematic platform");
    }
    _travel = travel;
    _travelSeconds = 2;
}

void SimulationBody::advancePlatform()
{
    if (_travelSeconds <= 0)
    {
        return;
    }
    // Smoothstep over two seconds limits acceleration at both ends. Integrate
    // differences so a domain transfer can rotate the remaining path.
    const auto progress = [](double remaining)
    {
        const auto t = 1.0 - 0.5 * remaining;
        return t * t * (3.0 - 2.0 * t);
    };
    const auto next = std::max(0.0, _travelSeconds - _world->stepSeconds());
    auto* transform = _owner->transform();
    auto matrix = transform->matrix();
    auto* domain = _owner->physicsDomain();
    const auto parentMatrix = domain->relativeMatrix(_owner->parent());
    if (!scene::detail::invertibleAffine(parentMatrix))
    {
        return;
    }
    const auto movement = glm::inverse(glm::mat3(parentMatrix)) * _travel;
    matrix[3] += glm::vec4(movement * float(progress(next) - progress(_travelSeconds)), 0);
    transform->setMatrix(matrix);
    _travelSeconds = next;
}

void SimulationBody::publish()
{
    auto* body = _owner->getComponent<RigidBody>();
    if (body && !_invalidFrame && _settings.mode == RigidBody::Mode::Dynamic)
    {
        const auto pose = _world->state(_handle).pose;
        auto* domain = _owner->physicsDomain();
        if (!domain || !_owner->parent())
        {
            return;
        }
        const auto parentMatrix = domain->relativeMatrix(_owner->parent());
        if (!scene::detail::invertibleAffine(parentMatrix))
        {
            return;
        }
        const auto matrix = glm::affineInverse(parentMatrix) * bg2e::scene::TransformComponent::recompose(
            glm::mat3_cast(pose.orientation), _scale, glm::vec3(pose.position));
        if (scene::detail::invertibleAffine(matrix))
        {
            _owner->transform()->setMatrix(matrix);
        }
    }
}

}
