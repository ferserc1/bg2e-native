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

#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include "SimulationSession.hpp"
#include "SimulationJobs.hpp"
#include "DomainTransfer.hpp"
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
using Controller = bg2e::scene::CharacterControllerComponent;
using FirstPerson = bg2e::scene::FirstPersonControllerComponent;
using Collider = bg2e::scene::ColliderComponent;
using RigidBody = bg2e::scene::RigidBodyComponent;

void validateSource(Node& node, Node*& eyes)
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
    if (auto* controller = node.getComponent<Controller>())
    {
        controller->configuration();
    }
    if (auto* input = node.getComponent<FirstPerson>())
    {
        if (eyes)
        {
            throw std::invalid_argument("Enable only one first-person visitor");
        }
        eyes = input->eyes();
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
        validateSource(*child, eyes);
    }
}

}

SimulationSession::SimulationSession(std::shared_ptr<Node> root) : authored(std::move(root))
{
    if (!authored || authored->disabled() || authored->parent() || !authored->scene())
    {
        throw std::invalid_argument("Simulation requires an active scene root");
    }
    Node* visitorEyes = nullptr;
    validateSource(*authored, visitorEyes);
    // RendererDeferred takes the first camera in traversal order. Publish
    // exactly one camera even when the editor camera precedes the visitor.
    auto* camera = visitorEyes ? visitorEyes->camera() : authored->scene()->mainCamera();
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
                          SimulationBody* owner, bool character) -> void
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
            character = false;
        }
        if (auto* controller = source.getComponent<Controller>())
        {
            character = true;
            copy->addComponent(controller->clone());
            if (!copy->transform())
            {
                copy->addComponent(new bg2e::scene::TransformComponent());
            }
            _characters.push_back({copy, domainIndex, controller->configuration()});
            if (auto* input = source.getComponent<FirstPerson>())
            {
                copy->addComponent(input->clone());
                _eyes = active->second.get();
                setPlayer(copy);
            }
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
        if (rigid || (collider && !owner && !character))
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
            if (!character)
            {
                target->addPiece(std::move(piece));
            }
        }
        for (const auto& child : source.children())
        {
            visit(visit, *child, domainIndex, owner, character);
        }
    };
    bind(bind, *authored, 0, nullptr, false);
    for (const auto& body : _bodies)
    {
        body->prepare(_runtime);
    }
    for (auto& character : _characters)
    {
        const auto feet = glm::dvec3(character.node->transform()->matrix()[3]);
        character.handle = world(character.domain).createCharacter(character.settings, feet);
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
    for (auto& character : _characters)
    {
        if (character.node.get() == &owner)
        {
            transferCharacter(character, destination);
            return;
        }
    }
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

void SimulationSession::raisePlatform(const Node& owner)
{
    _owners.at(&owner)->drivePlatform({0, 2, 0});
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
    if (_eyes || !std::isfinite(metres) || _owners.contains(camera) || camera->getComponent<DomainComponent>())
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

Node* SimulationSession::visitor() const
{
    return _eyes ? _eyes->parent() : nullptr;
}

void SimulationSession::visitorInput(glm::vec2 axes, glm::vec2 mouseDelta, bool jump)
{
    auto* root = visitor();
    if (!root)
    {
        return;
    }
    _axes = axes / std::max(1.0f, glm::length(axes));
    _jump |= jump;
    const auto& input = root->getComponent<FirstPerson>()->settings();
    const auto delta = glm::radians(input.sensitivity) * mouseDelta;
    auto matrix = root->transform()->matrix();
    const auto yaw = std::atan2(matrix[2].x, matrix[2].z) - delta.x;
    root->transform()->setMatrix(glm::rotate(glm::translate(glm::mat4(1), glm::vec3(matrix[3])),
        yaw, glm::vec3(0, 1, 0)));
    const auto eye = _eyes->transform()->matrix();
    const float limit = glm::radians(input.pitchLimit);
    const auto pitch = std::clamp(std::atan2(eye[1].z, eye[1].y) - delta.y, -limit, limit);
    _eyes->transform()->setMatrix(glm::rotate(glm::translate(glm::mat4(1), glm::vec3(eye[3])),
        pitch, glm::vec3(1, 0, 0)));
}

void SimulationSession::clearVisitorInput()
{
    _axes = glm::vec2(0);
    _jump = false;
}

void SimulationSession::prepareVisitor(Character& character)
{
    auto* node = character.node.get();
    const auto speed = node->getComponent<FirstPerson>()->settings().speed;
    character.command = glm::mat3(node->transform()->matrix()) * glm::vec3(_axes.x, 0, _axes.y) * speed;
    world(character.domain).setCharacterIntent(character.handle,
        {{character.command.x, character.command.z}, std::exchange(_jump, false)});
}

void SimulationSession::publishCharacter(Character& character)
{
    auto* transform = character.node->transform();
    auto matrix = transform->matrix();
    matrix[3] = glm::vec4(glm::vec3(world(character.domain).characterState(character.handle).feet), 1);
    transform->setMatrix(matrix);
}

void SimulationSession::teleportVisitor(glm::dvec3 feet)
{
    for (auto& character : _characters)
    {
        if (character.node.get() == visitor())
        {
            world(character.domain).teleportCharacter(character.handle, feet);
            clearVisitorInput();
            character.command = glm::vec3(0);
            publishCharacter(character);
            return;
        }
    }
    throw std::invalid_argument("No first-person visitor");
}

void SimulationSession::transferCharacter(Character& character, size_t destination)
{
    auto& source = _domains.at(character.domain);
    auto& target = _domains.at(destination);
    if (&source == &target)
    {
        throw std::invalid_argument("Choose a different destination domain");
    }
    const DomainTransfer frame(*source.node, *target.node);
    const auto state = source.world->characterState(character.handle);
    auto* transform = character.node->transform();
    const auto pose = frame.convert({state.feet, glm::quat_cast(glm::mat3(transform->matrix()))});
    // Project the heading onto the new domain's horizontal plane.
    const auto back = pose.orientation * glm::vec3(0, 0, 1);
    const auto right = pose.orientation * glm::vec3(1, 0, 0);
    const auto yaw = std::abs(back.y) < 0.99999f ? std::atan2(back.x, back.z) : std::atan2(-right.z, right.x);
    const auto local = DomainTransfer::matrix({pose.position, glm::angleAxis(yaw, glm::vec3(0, 1, 0))}, glm::vec3(1));
    std::vector<Node::ChildList> lists{{source.node, source.node->children()}, {target.node, target.node->children()}};
    std::erase(lists[0].children, character.node);
    lists[1].children.push_back(character.node);
    const auto handle = target.world->createCharacter(character.settings, pose.position,
        frame.rotation * (state.velocity - character.command));
    try
    {
        Node::setChildLists(std::move(lists));
    }
    catch (...)
    {
        target.world->destroyCharacter(handle);
        throw;
    }
    source.world->destroyCharacter(character.handle);
    character.domain = destination;
    character.handle = handle;
    character.command = glm::vec3(0);
    transform->setMatrix(local);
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
        for (auto& character : _characters)
        {
            if (_domains[character.domain].due && character.node.get() == visitor())
            {
                prepareVisitor(character);
            }
        }
        _jobs->solve(_batch);
        for (auto& character : _characters)
        {
            if (_domains[character.domain].due)
            {
                publishCharacter(character);
            }
        }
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
