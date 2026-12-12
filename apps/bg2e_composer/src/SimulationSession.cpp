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

#include "SimulationSession.hpp"
#include "SimulationJobs.hpp"
#include "EvaluatedSceneSnapshot.hpp"
#include "command/SceneRetention.hpp"

#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace bg2e_composer {
namespace {

using Node = bg2e::scene::Node;
using DomainComponent = bg2e::scene::PhysicsDomainComponent;
using Collider = bg2e::scene::ColliderComponent;
using RigidBody = bg2e::scene::RigidBodyComponent;

void validateSource(Node& node)
{
    if (node.disabled())
    {
        return;
    }
    for (const auto& component : node.orderedComponents())
    {
        // Builder output is already evaluated. Never run plugin code against
        // a partial graph or copy an unknown native reference into the preview.
        const auto& instance = *component;
        if (!command::supportedComponent(instance) &&
            typeid(instance) != typeid(bg2e::scene::GeometryBuilderComponent))
        {
            throw std::invalid_argument("Cannot isolate " + instance.typeName() + " on " + node.name());
        }
    }
    if (auto* domain = node.getComponent<DomainComponent>())
    {
        if (auto error = domain->frameError(); !error.empty())
        {
            throw std::invalid_argument(error);
        }
    }
    if (auto* body = node.getComponent<RigidBody>())
    {
        body->frame();
    }
    if (auto* collider = node.getComponent<Collider>(); collider && !collider->domain())
    {
        throw std::invalid_argument("Collider outside a physics domain: " + node.name());
    }
    for (const auto& child : node.children())
    {
        validateSource(*child);
    }
}

}

SimulationSession::SimulationSession(std::shared_ptr<Node> root) : authored(std::move(root))
{
    if (!authored || authored->disabled() || authored->parent() || !authored->scene())
    {
        throw std::invalid_argument("Simulation requires an active scene root");
    }
    validateSource(*authored);
    auto* camera = authored->scene()->mainCamera();
    if (!camera || !camera->projection())
    {
        throw std::invalid_argument("Simulation requires an active camera");
    }

    const auto* projection = camera->projection();
    if (typeid(*projection) != typeid(bg2e::math::PerspectiveProjection) &&
        typeid(*projection) != typeid(bg2e::math::OpticalProjection) &&
        typeid(*projection) != typeid(bg2e::math::OrthographicProjection))
    {
        throw std::invalid_argument("Simulation requires an independently cloneable built-in projection");
    }

    // Freeze evaluated transforms, lights and materials. The snapshot uses
    // independent instance state and read-only geometry leases. No controllers,
    // selection handles, gizmos or generator callbacks cross the boundary.
    EvaluatedSceneSnapshot snapshot(authored);
    while (!snapshot.advance())
    {
        // Complete the snapshot at the settled frame boundary before publishing it.
    }
    if (!snapshot.warnings.empty())
    {
        throw std::runtime_error(snapshot.warnings);
    }
    _scene = snapshot.scene;
    preview = snapshot.nodes.at(authored.get());
    auto active = snapshot.nodes.find(camera->ownerNode());
    if (active == snapshot.nodes.end() || active->second->disabled())
    {
        throw std::invalid_argument("The active camera is outside the enabled preview");
    }
    active->second->addComponent(camera->clone());
    _scene->setMainCamera(active->second->camera());

    // Traverse in authoring order, including nested domains. Only the local
    // gravity enters the solver. Domain-to-scene transport stays in the graph.
    const auto bind = [&](auto&& visit, Node& source, size_t domainIndex,
                          SimulationBody* owner) -> void
    {
        if (source.disabled())
        {
            return;
        }
        auto copy = snapshot.nodes.at(&source);
        if (auto* domain = source.getComponent<DomainComponent>())
        {
            copy->addComponent(domain->clone());
            bg2e::physics::WorldSettings settings;
            settings.gravity = domain->gravity();
            _domains.push_back({copy, std::make_unique<bg2e::physics::World>(_runtime, settings)});
            domainIndex = _domains.size() - 1;
            owner = nullptr;
        }
        auto* rigid = source.getComponent<RigidBody>();
        auto* collider = source.getComponent<Collider>();
        if (rigid)
        {
            copy->addComponent(rigid->clone());
            _rigidOwners.push_back(copy.get());
        }
        // An ownerless collider creates a static object only for its own node.
        // Its children inherit the domain, never that static object.
        auto* target = owner;
        if (rigid || (collider && !owner))
        {
            auto& current = _domains.at(domainIndex);
            auto entry = std::make_unique<SimulationBody>(*current.world, copy);
            current.bodies.push_back(entry.get());
            target = entry.get();
            _owners.emplace(copy.get(), target);
            _bodies.push_back(std::move(entry));
            if (rigid)
            {
                owner = target;
            }
        }
        if (collider)
        {
            auto piece = std::static_pointer_cast<Collider>(collider->clone());
            copy->addComponent(piece);
            target->addPiece(std::move(piece));
        }
        for (const auto& child : source.children())
        {
            visit(visit, *child, domainIndex, owner);
        }
    };
    bind(bind, *authored, 0, nullptr);
    for (const auto& body : _bodies)
    {
        body->prepare(_runtime);
    }
    _batch.reserve(_domains.size());
    _jobs = std::make_unique<SimulationJobs>(_domains.size());
}

SimulationSession::~SimulationSession() = default;

bg2e::physics::BodyHandle SimulationSession::body(const bg2e::scene::Node& owner) const
{
    return _owners.at(&owner)->handle();
}

void SimulationSession::setPlayer(std::weak_ptr<Node> player)
{
    _player = std::move(player);
}

void SimulationSession::transfer(const Node& owner, size_t destination)
{
    auto* entry = _owners.at(&owner);
    auto& target = _domains.at(destination);
    auto source = std::ranges::find_if(_domains, [&](const Domain& domain)
    {
        return domain.node.get() == entry->owner().parent();
    });
    if (source == _domains.end() || source->node == target.node || !entry->owner().getComponent<RigidBody>())
    {
        throw std::invalid_argument("Choose a rigid body and a different domain");
    }
    // Reserve the index before staging the native body. After publication all
    // remaining index changes are allocation-free.
    target.bodies.reserve(target.bodies.size() + 1);
    entry->transfer(*target.world, target.node);
    std::erase(source->bodies, entry);
    target.bodies.push_back(entry);
}

void SimulationSession::drivePlatform(const Node& owner)
{
    _owners.at(&owner)->drivePlatform();
}

void SimulationSession::moveDomain(size_t index, float offset, float yawDegrees)
{
    auto& node = domainNode(index);
    if (!std::isfinite(offset) || !std::isfinite(yawDegrees))
    {
        throw std::invalid_argument("Invalid domain movement");
    }
    if (!node.transform())
    {
        node.addComponent(new bg2e::scene::TransformComponent());
    }
    auto matrix = node.transform()->matrix();
    matrix[3].x += offset;
    node.transform()->setMatrix(glm::rotate(matrix, glm::radians(yawDegrees), glm::vec3(0, 1, 0)));
}

void SimulationSession::moveCamera(float metres)
{
    auto* camera = _scene->mainCamera()->ownerNode();
    if (!std::isfinite(metres) || _owners.contains(camera) || camera->getComponent<DomainComponent>())
    {
        throw std::invalid_argument("Move a separate preview camera");
    }
    if (!camera->transform())
    {
        camera->addComponent(new bg2e::scene::TransformComponent());
    }
    auto matrix = camera->transform()->matrix();
    const float length = glm::length(glm::vec3(camera->worldMatrix()[2]));
    if (!(length > 0))
    {
        throw std::invalid_argument("Invalid camera direction");
    }
    matrix[3] -= matrix[2] * (metres / length);
    camera->transform()->setMatrix(matrix);
}

void SimulationSession::advance(float seconds)
{
    if (!std::isfinite(seconds) || seconds < 0)
    {
        throw std::invalid_argument("Invalid simulation frame duration");
    }
    if (_domains.empty())
    {
        return;
    }
    auto player = _player.lock();
    auto* occupied = player.get();
    while (occupied && !occupied->getComponent<DomainComponent>())
    {
        occupied = occupied->parent();
    }
    const auto camera = _scene->mainCamera()->ownerNode()->worldPosition();
    constexpr int maxSteps = 8;
    for (auto& domain : _domains)
    {
        auto* component = domain.node->getComponent<DomainComponent>();
        if (auto error = component->frameError(); !error.empty())
        {
            throw std::runtime_error(error);
        }
        const float limit = component->suspensionDistance();
        // A 5% inner band prevents repeated suspend/resume near the threshold.
        const bool paused = limit > 0 && occupied != domain.node.get() &&
            glm::distance(camera, domain.node->worldPosition()) > limit * (domain.paused ? 0.95f : 1.0f);
        if (paused || domain.paused)
        {
            domain.elapsed = 0;
            domain.paused = paused;
            if (paused)
            {
                continue;
            }
            // Reconcile edits before solving. The incoming delta may span the
            // entire pause, so resume with at most one fresh tick.
            domain.world->setGravity(component->gravity());
            domain.elapsed = std::min(seconds, domain.world->stepSeconds());
        }
        else
        {
            const double step = domain.world->stepSeconds();
            domain.elapsed += std::min<double>(seconds, maxSteps * step);
        }
    }

    for (int tick = 0; tick < maxSteps; ++tick)
    {
        _batch.clear();
        for (auto& domain : _domains)
        {
            domain.due = !domain.paused && domain.elapsed >= domain.world->stepSeconds();
            if (!domain.due)
            {
                continue;
            }
            for (auto* body : domain.bodies)
            {
                body->advancePlatform();
                body->prepare(_runtime);
            }
            _batch.push_back(domain.world.get());
        }
        if (_batch.empty())
        {
            break;
        }
        _jobs->solve(_batch);
        for (auto& domain : _domains)
        {
            if (domain.due)
            {
                domain.elapsed -= domain.world->stepSeconds();
                for (auto* body : domain.bodies)
                {
                    body->publish();
                }
            }
        }
    }
}

}
