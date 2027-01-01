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
#include <bg2e/physics/SimulationDelegate.hpp>
#include <bg2e/physics/DomainTransfer.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/TriggerBaseComponent.hpp>
#include "SimulationBody.hpp"
#include "SimulationJobs.hpp"

#include <algorithm>
#include <optional>
#include <set>
#include <utility>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace bg2e::physics {
namespace {
using Node = bg2e::scene::Node;
using DomainComponent = bg2e::scene::PhysicsDomainComponent;
using Controller = bg2e::scene::CharacterControllerComponent;
using Collider = bg2e::scene::ColliderComponent;
using RigidBody = bg2e::scene::RigidBodyComponent;
using Trigger = bg2e::scene::TriggerBaseComponent;

bool enabledInScene(Node* node, const Node* root)
{
    while (node && node->enabled())
    {
        if (node == root)
        {
            return true;
        }
        node = node->parent();
    }
    return false;
}

bool sameVolume(const Geometry& a, const Geometry& b)
{
    if (const auto* box = std::get_if<Box>(&a))
    {
        return std::holds_alternative<Box>(b) && box->size == std::get<Box>(b).size;
    }
    if (const auto* sphere = std::get_if<Sphere>(&a))
    {
        return std::holds_alternative<Sphere>(b) && sphere->radius == std::get<Sphere>(b).radius;
    }
    if (const auto* capsule = std::get_if<Capsule>(&a))
    {
        const auto* other = std::get_if<Capsule>(&b);
        return other && capsule->radius == other->radius && capsule->height == other->height;
    }
    const auto* cylinder = std::get_if<Cylinder>(&a);
    const auto* other = std::get_if<Cylinder>(&b);
    return cylinder && other && cylinder->radius == other->radius && cylinder->height == other->height;
}

}

struct SimulationDelegate::TriggerState {
    struct Sensor {
        size_t participant;
        World* world = nullptr;
        BodyHandle handle{};
        Pose pose{};
        bool invalid = false;
    };

    // Participant indices survive native body rebuilds and preserve scene order.
    using Pair = std::pair<size_t, size_t>;
    struct Event {
        Pair pair;
        bool entered;
        std::optional<scene::CollisionInfo> collision{};
    };

    std::weak_ptr<scene::UIInteractionComponent> interaction;
    bool escapeHeld = false;

    std::vector<Sensor> sensors;
    std::vector<std::pair<size_t, SimulationBody*>> rigid;
    std::set<Pair> active;
    std::set<Pair> touching;
    std::vector<Event> events;
};

SimulationDelegate::SimulationDelegate()
{
    _input.setIgnoreDisabled(true);
}

SimulationDelegate::~SimulationDelegate()
{
    stop();
}

std::weak_ptr<scene::UIInteractionComponent>& SimulationDelegate::interaction()
{
    return _triggers->interaction;
}

bool SimulationDelegate::isRunning() const
{
    return bool(_scene);
}

scene::Scene* SimulationDelegate::scene() const
{
    return _scene.get();
}

void SimulationDelegate::start(std::shared_ptr<scene::Scene> source)
{
    if (_scene || !source || source->isSimulating() || !source->rootNode() || source->rootNode()->disabled())
    {
        throw std::invalid_argument("Simulation requires an idle delegate and an enabled scene");
    }
    source->configuredMainCamera();
    _scene = std::move(source);
    try
    {
        ++*_scene->_mutationGeneration;
        initialize();
        _scene->_simulation = this;
        auto* player = _scene->mainPlayer();
        auto available = _scene->players();
        if (std::ranges::find(available, player) != available.end())
        {
            _scene->setActivePlayer(player);
        }
        for (const auto& item : _participants)
        {
            ++_started;
            item.component->simulationStarted();
        }
    }
    catch (...)
    {
        stop();
        throw;
    }
}

void SimulationDelegate::stop() noexcept
{
    if (!_scene)
    {
        return;
    }
    _shortcuts.resetModifiers();
    _suspendedAt.reset();
    if (_scene->_simulation == this)
    {
        _scene->setActivePlayer(nullptr);
        while (_started)
        {
            _participants[--_started].component->simulationStopped();
        }
        releaseCursor();
        _scene->_simulation = nullptr;
    }
    _jobs.reset();
    _batch.clear();
    _triggers.reset();
    _participants.clear();
    _characters.clear();
    _owners.clear();
    _rigidOwners.clear();
    _bodies.clear();
    _domains.clear();
    _suspensionAnchor.reset();
    _globalElapsed = 0;
    ++*_scene->_mutationGeneration;
    _scene.reset();
}

void SimulationDelegate::setShortcuts(const Shortcuts& shortcuts)
{
    app::Shortcuts bindings;
    auto bind = [&](app::Shortcuts::ShortcutData chord, auto callback)
    {
        if (chord.key != app::KeyEvent::KeyUnknown)
        {
            chord.handler = callback;
            bindings.addShortcutMapper(chord);
        }
    };
    bind(shortcuts.releaseCursor, [this]
    {
        releaseIfNeeded();
    });
    bind(shortcuts.stop, [this]
    {
        stop();
    });
    _shortcuts = std::move(bindings);
}

bool SimulationDelegate::captureCursor()
{
    if (!_scene || (_triggers && !interaction().expired()) || (!relativeMouseMode() && !setRelativeMouseMode(true)))
    {
        return false;
    }
    _suspendedAt.reset();
    return true;
}

bool SimulationDelegate::releaseCursor() noexcept
{
    return releaseMouse(false);
}

bool SimulationDelegate::captureSuspended() const
{
    return _suspendedAt && *_suspendedAt == relativeMouseRevision() && !relativeMouseMode();
}

bool SimulationDelegate::restoreCapture()
{
    return !captureSuspended() || captureCursor();
}

bool SimulationDelegate::releaseIfNeeded() noexcept
{
    return releaseMouse(true);
}

bool SimulationDelegate::releaseMouse(bool temporary) noexcept
{
    if (!_scene || !relativeMouseMode())
    {
        if (!temporary)
        {
            _suspendedAt.reset();
        }
        return true;
    }
    if (!setRelativeMouseMode(false))
    {
        return false;
    }
    if (temporary)
    {
        _suspendedAt = relativeMouseRevision();
    }
    else
    {
        _suspendedAt.reset();
    }
    if (_releasingCursor)
    {
        return true;
    }
    // A component may request release during another graph input event.
    // Keep the outer visitor and its payload intact.
    _releasingCursor = true;
    scene::InputVisitor notification;
    notification.setIgnoreDisabled(true);
    notification.mouseCaptureLost(_scene->rootNode());
    _releasingCursor = false;
    return true;
}

void SimulationDelegate::keyDown(const app::KeyEvent& event)
{
    if (!_scene || (event.key() == app::KeyEvent::KeyEscape && _triggers->escapeHeld))
    {
        return;
    }
    if (auto station = interaction().lock())
    {
        if (event.key() == app::KeyEvent::KeyEscape)
        {
            _triggers->escapeHeld = true;
        }
        station->keyDown(event);
        return;
    }
    _input.keyDown(_scene->rootNode(), event);
    _shortcuts.keyDown(event);
}

void SimulationDelegate::keyUp(const app::KeyEvent& event)
{
    if (!_scene || (event.key() == app::KeyEvent::KeyEscape && std::exchange(_triggers->escapeHeld, false)))
    {
        return;
    }
    if (auto station = interaction().lock())
    {
        station->keyUp(event);
        return;
    }
    _input.keyUp(_scene->rootNode(), event);
    _shortcuts.keyUp(event);
}

void SimulationDelegate::mouseMove(int x, int y)
{
    if (_scene && interaction().expired())
    {
        _input.mouseMove(_scene->rootNode(), x, y);
    }
}

void SimulationDelegate::relativeMouseMove(int dx, int dy)
{
    if (auto station = _scene ? interaction().lock() : nullptr)
    {
        station->relativeMouseMove(dx, dy);
    }
    else if (_scene)
    {
        _input.relativeMouseMove(_scene->rootNode(), dx, dy);
    }
}

void SimulationDelegate::mouseButtonDown(int button, int x, int y)
{
    if (_scene && interaction().expired())
    {
        _input.mouseButtonDown(_scene->rootNode(), button, x, y);
    }
}

void SimulationDelegate::mouseButtonUp(int button, int x, int y)
{
    if (_scene && interaction().expired())
    {
        _input.mouseButtonUp(_scene->rootNode(), button, x, y);
    }
}

void SimulationDelegate::mouseWheel(int dx, int dy)
{
    if (_scene && interaction().expired())
    {
        _input.mouseWheel(_scene->rootNode(), dx, dy);
    }
}

void SimulationDelegate::focusLost()
{
    if (_scene)
    {
        _shortcuts.resetModifiers();
        if (auto station = interaction().lock())
        {
            station->focusLost();
        }
        releaseIfNeeded();
        _triggers->escapeHeld = false;
        _input.focusLost(_scene->rootNode());
    }
}

void SimulationDelegate::initialize()
{
    _triggers = std::make_unique<TriggerState>();
    bindSubtree(*_scene->rootNode());
}

void SimulationDelegate::bindSubtree(Node& root)
{
    if (!enabledInScene(&root, _scene->rootNode()))
    {
        return;
    }
    const auto firstDomainCount = _domains.size();
    const auto firstBody = _bodies.size();
    const auto firstCharacter = _characters.size();
    // Traverse in authoring order, including nested domains. Only the local
    // gravity enters the solver. Domain-to-scene transport stays in the graph.
    const auto bind = [&](auto&& visit, Node& source, size_t domainIndex,
                          SimulationBody* owner, bool character) -> void
    {
        if (source.disabled())
        {
            return;
        }
        auto node = source.shared_from_this();
        if (auto* domain = source.getComponent<DomainComponent>())
        {
            if (auto error = domain->frameError(); !error.empty())
            {
                throw std::invalid_argument(error);
            }
            bg2e::physics::WorldSettings settings;
            settings.gravity = domain->gravity();
            settings.stepSeconds = 1.0f / static_cast<float>(domain->updateFrequency());
            _domains.push_back({node, std::make_unique<bg2e::physics::World>(_runtime, settings)});
            domainIndex = _domains.size() - 1;
            owner = nullptr;
            character = false;
        }
        if (auto* controller = source.getComponent<Controller>())
        {
            character = true;
            const auto settings = controller->configuration();
            if (!node->transform())
            {
                node->addComponent(new bg2e::scene::TransformComponent());
            }
            _characters.push_back({node, domainIndex, settings});
        }
        auto* rigid = source.getComponent<RigidBody>();
        auto* collider = source.getComponent<Collider>();
        size_t bodyIndex = SIZE_MAX;
        for (const auto& component : node->orderedComponents())
        {
            const size_t index = _participants.size();
            if (dynamic_cast<Trigger*>(component.get()))
            {
                if (domainIndex == SIZE_MAX)
                {
                    std::cerr << "Skipping sensor outside a physics domain: " << source.name() << '\n';
                }
                else
                {
                    _triggers->sensors.push_back({index});
                }
            }
            else if (component.get() == rigid || (!rigid && component.get() == collider))
            {
                bodyIndex = index;
            }
            else if (dynamic_cast<Controller*>(component.get()))
            {
                _characters.back().participant = index;
            }
            _participants.push_back({component, node, domainIndex});
        }
        if (rigid)
        {
            rigid->frame();
            _rigidOwners.push_back(node.get());
        }
        // An ownerless collider creates a static object only for its own node.
        // Its children inherit the domain, never that static object.
        if (collider && !collider->domain())
        {
            throw std::invalid_argument("Collider outside a physics domain: " + source.name());
        }
        auto* target = owner;
        if (rigid || (collider && !owner && !character))
        {
            auto& current = _domains.at(domainIndex);
            auto entry = std::make_unique<SimulationBody>(*current.world, node);
            current.bodies.push_back(entry.get());
            target = entry.get();
            _owners.emplace(node.get(), target);
            _bodies.push_back(std::move(entry));
            _triggers->rigid.emplace_back(bodyIndex, target);
            if (rigid)
            {
                owner = target;
            }
        }
        if (collider)
        {
            auto piece = std::static_pointer_cast<Collider>(collider->shared_from_this());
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
    size_t domain = SIZE_MAX;
    SimulationBody* inherited = nullptr;
    bool characterRoot = false;
    for (auto* parent = root.parent(); parent; parent = parent->parent())
    {
        if (parent->getComponent<DomainComponent>())
        {
            auto found = std::ranges::find(_domains, parent->shared_from_this(), &Domain::node);
            if (found == _domains.end())
            {
                throw std::invalid_argument("Parent domain is outside the running simulation");
            }
            domain = static_cast<size_t>(found - _domains.begin());
            break;
        }
        if (parent->rigidBody())
        {
            inherited = _owners.at(parent);
        }
        if (auto* controller = parent->getComponent<Controller>())
        {
            controller->configuration();
            characterRoot = true;
        }
    }
    bind(bind, root, domain, inherited, characterRoot);
    for (size_t i = firstBody; i < _bodies.size(); ++i)
    {
        _bodies[i]->prepare(_runtime);
    }
    if (inherited)
    {
        inherited->prepare(_runtime);
    }
    for (size_t i = firstCharacter; i < _characters.size(); ++i)
    {
        auto& character = _characters[i];
        const auto feet = glm::dvec3(character.node->transform()->matrix()[3]);
        character.handle = world(character.domain).createCharacter(character.settings, feet);
        character.registered = true;
    }
    prepareContacts(true);
    _batch.reserve(_domains.size());
    if (!_jobs || firstDomainCount != _domains.size())
    {
        _jobs = std::make_unique<SimulationJobs>(_domains.size());
    }
}

void SimulationDelegate::attachSubtree(Node& root)
{
    try
    {
        bindSubtree(root);
        while (_started < _participants.size())
        {
            _participants[_started++].component->simulationStarted();
        }
    }
    catch (...)
    {
        detachSubtree(root);
        throw;
    }
}

void SimulationDelegate::validateRemoval(Node& root) const
{
    const auto hasCamera = [&](auto&& visit, Node& node) -> bool
    {
        if (&node == &root || node.disabled())
        {
            return false;
        }
        if (node.camera())
        {
            return true;
        }
        return std::ranges::any_of(node.children(), [&](const auto& child)
        {
            return visit(visit, *child);
        });
    };
    if (!hasCamera(hasCamera, *_scene->rootNode()))
    {
        throw std::invalid_argument("A running scene requires an enabled camera");
    }
    if (!root.getComponent<DomainComponent>() && enabledInScene(&root, _scene->rootNode()))
    {
        for (auto* parent = root.parent(); parent; parent = parent->parent())
        {
            if (parent->getComponent<DomainComponent>())
            {
                break;
            }
            if (auto* character = parent->getComponent<Controller>())
            {
                // Validate the character with the departing branch excluded.
                root.setEnabled(false);
                try
                {
                    character->configuration();
                }
                catch (...)
                {
                    root.setEnabled(true);
                    throw;
                }
                root.setEnabled(true);
                break;
            }
        }
    }
}

void SimulationDelegate::detachSubtree(Node& root)
{
    auto removing = [&](Node* node)
    {
        while (node && node != &root)
        {
            node = node->parent();
        }
        return node != nullptr;
    };
    for (auto& body : _bodies)
    {
        if (!removing(&body->owner()))
        {
            body->removePieces(root, _runtime);
        }
    }
    if (auto* player = _scene->activePlayer(); player && removing(player->ownerNode()))
    {
        _scene->setActivePlayer(nullptr);
    }
    std::vector<size_t> participants(_participants.size(), SIZE_MAX);
    size_t next = 0;
    for (size_t i = 0; i < participants.size(); ++i)
    {
        if (!removing(_participants[i].node.lock().get()))
        {
            participants[i] = next++;
        }
    }
    for (size_t i = _started; i > 0; --i)
    {
        if (participants[i - 1] == SIZE_MAX)
        {
            _participants[i - 1].component->simulationStopped();
            --_started;
        }
    }
    auto& triggers = *_triggers;
    std::erase_if(triggers.sensors, [&](auto& sensor)
    {
        auto id = participants.at(sensor.participant);
        if (id == SIZE_MAX && sensor.world)
        {
            sensor.world->destroyBody(sensor.handle);
        }
        sensor.participant = id;
        return id == SIZE_MAX;
    });
    std::erase_if(triggers.rigid, [&](auto& entry)
    {
        entry.first = participants.at(entry.first);
        return entry.first == SIZE_MAX;
    });
    const auto remap = [&](auto& pairs)
    {
        std::set<TriggerState::Pair> active;
        for (auto [a, b] : pairs)
        {
            if (participants[a] != SIZE_MAX && participants[b] != SIZE_MAX)
            {
                active.emplace(participants[a], participants[b]);
            }
        }
        active.swap(pairs);
    };
    remap(triggers.active);
    remap(triggers.touching);
    std::erase_if(_characters, [&](auto& character)
    {
        if (removing(character.node.get()))
        {
            if (character.registered)
            {
                world(character.domain).destroyCharacter(character.handle);
            }
            return true;
        }
        character.participant = participants.at(character.participant);
        return false;
    });
    std::vector<size_t> domains(_domains.size(), SIZE_MAX);
    next = 0;
    for (size_t i = 0; i < _domains.size(); ++i)
    {
        auto& domain = _domains[i];
        if (!removing(domain.node.get()))
        {
            domains[i] = next++;
        }
        std::erase_if(domain.bodies, [&](auto* body)
        {
            return removing(&body->owner());
        });
    }
    std::erase_if(_rigidOwners, removing);
    std::erase_if(_owners, [&](const auto& entry)
    {
        return removing(&entry.second->owner());
    });
    std::erase_if(_bodies, [&](const auto& body)
    {
        return removing(&body->owner());
    });
    std::erase_if(_domains, [&](const auto& domain)
    {
        return removing(domain.node.get());
    });
    std::erase_if(_participants, [&](const auto& item)
    {
        return removing(item.node.lock().get());
    });
    for (auto& item : _participants)
    {
        if (item.domain != SIZE_MAX)
        {
            item.domain = domains.at(item.domain);
        }
    }
    for (auto& character : _characters)
    {
        character.domain = domains.at(character.domain);
    }
    _batch.clear();
    for (const auto& sensor : triggers.sensors)
    {
        if (sensor.world)
        {
            sensor.world->bindParticipant(sensor.handle, sensor.participant);
        }
    }
    // Remaining rigid and character handles are rebound before each solving tick.
}

bg2e::physics::BodyHandle SimulationDelegate::body(const bg2e::scene::Node& owner) const
{
    return _owners.at(&owner)->handle();
}

void SimulationDelegate::setSuspensionAnchor(std::weak_ptr<Node> node)
{
    _suspensionAnchor = std::move(node);
}

void SimulationDelegate::updateParticipantDomain(const Node& root, size_t destination)
{
    for (auto& item : _participants)
    {
        for (auto* node = item.component->ownerNode(); node; node = node->parent())
        {
            if (node == &root)
            {
                item.domain = destination;
                break;
            }
            if (node->getComponent<DomainComponent>())
            {
                break;
            }
        }
    }
}

void SimulationDelegate::transfer(const Node& owner, size_t destination)
{
    for (auto& character : _characters)
    {
        if (character.node.get() == &owner)
        {
            transferCharacter(character, destination);
            updateParticipantDomain(owner, destination);
            return;
        }
    }
    auto* entry = _owners.at(&owner);
    auto& target = _domains.at(destination);
    auto source = std::ranges::find_if(_domains, [&](const Domain& domain)
    {
        return domain.node.get() == entry->owner().physicsDomainNode();
    });
    if (source == _domains.end() || source->node == target.node || !entry->owner().getComponent<RigidBody>())
    {
        throw std::invalid_argument("Choose a rigid body and a different domain");
    }
    // Independent bodies in the same world cannot follow this single-body
    // transfer. Nested domains retain their own worlds and can move with it.
    for (auto* body : source->bodies)
    {
        if (body == entry)
        {
            continue;
        }
        for (auto* ancestor = body->owner().parent(); ancestor; ancestor = ancestor->parent())
        {
            if (ancestor == &owner)
            {
                std::cerr << "Transfer independent descendant rigid bodies before transferring '"
                    << owner.name() << "'\n";
                return;
            }
        }
    }
    // Reserve the index before staging the native body. After publication all
    // remaining index changes are allocation-free.
    target.bodies.reserve(target.bodies.size() + 1);
    entry->transfer(*target.world, target.node);
    std::erase(source->bodies, entry);
    target.bodies.push_back(entry);
    updateParticipantDomain(owner, destination);
}

void SimulationDelegate::drivePlatform(const Node& owner)
{
    _owners.at(&owner)->drivePlatform();
}

void SimulationDelegate::drivePlatform(const Node& owner, glm::vec3 travel)
{
    _owners.at(&owner)->drivePlatform(travel);
}

bool SimulationDelegate::ownsBody(const Node& owner) const
{
    return _owners.contains(&owner);
}

void SimulationDelegate::publishCharacter(Character& character)
{
    character.node->getComponent<Controller>()->publishState(world(character.domain).characterState(character.handle));
}

void SimulationDelegate::teleport(const Node& owner, glm::dvec3 feet)
{
    for (auto& character : _characters)
    {
        if (character.node.get() == &owner)
        {
            world(character.domain).teleportCharacter(character.handle, feet);
            character.node->getComponent<Controller>()->stop();
            character.command = glm::vec3(0);
            publishCharacter(character);
            return;
        }
    }
    throw std::invalid_argument("Character does not belong to this simulation");
}

void SimulationDelegate::transferCharacter(Character& character, size_t destination)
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
    character.node->getComponent<Controller>()->stop();
}

void SimulationDelegate::prepareContacts(bool initializing)
{
    // A transfer or a shape edit can replace a native registration between ticks.
    for (const auto& [index, body] : _triggers->rigid)
    {
        auto& domain = _domains.at(_participants[index].domain);
        if (initializing || domain.due)
        {
            domain.world->bindParticipant(body->handle(), index);
        }
    }
    if (_triggers->sensors.empty())
    {
        return;
    }
    for (const auto& character : _characters)
    {
        world(character.domain).bindParticipant(character.handle, character.participant);
    }
    for (auto& sensor : _triggers->sensors)
    {
        const auto& item = _participants[sensor.participant];
        auto& domain = _domains.at(item.domain);
        if (!initializing && !domain.due)
        {
            continue;
        }
        auto node = item.node.lock();
        if (!enabledInScene(node.get(), _scene->rootNode()) || item.component->ownerNode() != node.get())
        {
            if (sensor.world)
            {
                sensor.world->destroyBody(sensor.handle);
                sensor.world = nullptr;
            }
            continue;
        }
        auto& target = *domain.world;
        Pose pose;
        Geometry geometry;
        if (const auto* error = static_cast<Trigger&>(*item.component).sensorGeometry(pose, geometry))
        {
            // Keep the last valid registration during transient transform edits.
            if (!sensor.invalid)
            {
                std::cerr << "Cannot update sensor on " << node->name() << ": " << error << '\n';
                sensor.invalid = true;
            }
            continue;
        }
        sensor.invalid = false;
        if (sensor.world == &target && sameVolume(target.shape(sensor.handle)->geometry(), geometry))
        {
            if (sensor.pose.position != pose.position || sensor.pose.orientation != pose.orientation)
            {
                target.setPose(sensor.handle, pose);
                sensor.pose = pose;
            }
            continue;
        }

        BodySettings settings;
        settings.shape = _runtime.createShape(std::move(geometry));
        settings.motion = Motion::Kinematic;
        settings.allowSleep = false;
        settings.pose = pose;
        auto candidate = target.registerBody(settings, true);
        target.bindParticipant(candidate, sensor.participant);
        if (sensor.world)
        {
            sensor.world->destroyBody(sensor.handle);
        }
        sensor.world = &target;
        sensor.handle = candidate;
        sensor.pose = pose;
    }
}

void SimulationDelegate::collectContacts()
{
    auto& state = *_triggers;
    std::set<TriggerState::Pair> touching;
    for (auto* solved : _batch)
    {
        for (const auto& hit : solved->solidContacts())
        {
            const TriggerState::Pair pair = std::minmax(hit.first, hit.second);
            if (!touching.insert(pair).second || state.touching.contains(pair))
            {
                continue;
            }
            const auto& domain = _domains[_participants[hit.first].domain];
            const auto frame = domain.node->worldMatrix();
            const auto normal = pair.first == hit.first ? hit.normal : -hit.normal;
            state.events.push_back({pair, true, scene::CollisionInfo{
                glm::vec3(frame * glm::vec4(hit.point, 1)), glm::mat3(frame) * normal, hit.relativeSpeed}});
        }
    }
    // Jolt omits contacts between sleeping bodies. Preserve those pairs and
    // pairs in slower domains until a solve can establish separation.
    for (const auto& pair : state.touching)
    {
        const auto& a = _participants[pair.first];
        const auto& b = _participants[pair.second];
        if (a.domain != b.domain || touching.contains(pair))
        {
            continue;
        }
        const auto& domain = _domains[a.domain];
        const auto sleeping = [&](const Participant& participant)
        {
            auto node = participant.node.lock();
            return node && !domain.world->isActive(body(*node));
        };
        if (!domain.due || (sleeping(a) && sleeping(b)))
        {
            touching.insert(pair);
        }
    }
    state.touching.swap(touching);

    if (state.sensors.empty())
    {
        return;
    }
    // Added and persisted contacts describe the whole step. Diff logical pairs
    // so compound subshape changes and native rebuilds do not cause false exits.
    std::set<TriggerState::Pair> current;
    for (auto* solved : _batch)
    {
        for (const auto& hit : solved->sensorContacts())
        {
            const auto& a = _participants.at(hit.sensor);
            const auto& b = _participants.at(hit.participant);
            auto other = b.node.lock();
            if (a.domain != b.domain || !enabledInScene(other.get(), _scene->rootNode()) ||
                a.component->ownerNode() == other.get() || b.component->ownerNode() != other.get())
            {
                continue;
            }
            const auto accepted = static_cast<Trigger&>(*a.component).triggerMask();
            const auto layers = hit.character ? static_cast<Controller&>(*b.component).settings().triggerMask :
                static_cast<RigidBody&>(*b.component).settings().triggerMask;
            if (accepted & layers)
            {
                current.emplace(hit.sensor, hit.participant);
            }
        }
    }
    for (const auto& pair : state.active)
    {
        const auto domain = _participants[pair.first].domain;
        if (!_domains[domain].due && domain == _participants[pair.second].domain)
        {
            current.insert(pair);
        }
        else if (!current.contains(pair))
        {
            state.events.push_back({pair, false});
        }
    }
    for (const auto& pair : current)
    {
        if (!state.active.contains(pair))
        {
            state.events.push_back({pair, true});
        }
    }
    state.active.swap(current);
}

void SimulationDelegate::dispatchContacts()
{
    std::vector<TriggerState::Event> events;
    events.swap(_triggers->events);
    const auto session = _scene;
    for (const auto& event : events)
    {
        const auto a = _participants[event.pair.first].node;
        const auto b = _participants[event.pair.second].node;
        if (!event.collision)
        {
            // Keep the sensor alive across callbacks that can change scene membership.
            const auto sensor = std::static_pointer_cast<Trigger>(_participants[event.pair.first].component);
            const bool broadcast = sensor->broadcastsTriggerEvents();
            if (auto owner = a.lock(); enabledInScene(owner.get(), session->rootNode()) && sensor->ownerNode() == owner.get())
            {
                if (event.entered)
                {
                    sensor->onSensorEnter(b);
                }
                else
                {
                    sensor->onSensorExit(b);
                }
            }
            if (_scene != session)
            {
                break;
            }
            if (!broadcast)
            {
                continue;
            }
        }

        const auto notify = [&](std::weak_ptr<Node> self, std::weak_ptr<Node> other, bool reverse)
        {
            auto node = self.lock();
            if (!enabledInScene(node.get(), session->rootNode()))
            {
                return;
            }
            // Callbacks can change membership. Keep the current recipients alive.
            const auto components = node->orderedComponents();
            for (const auto& component : components)
            {
                if (_scene != session)
                {
                    return;
                }
                if (component->ownerNode() != node.get())
                {
                    continue;
                }
                if (event.collision)
                {
                    auto info = *event.collision;
                    if (reverse)
                    {
                        info.normal = -info.normal;
                    }
                    component->onCollisionEnter(self, other, info);
                }
                else if (event.entered)
                {
                    component->onTriggerEnter(self, other);
                }
                else
                {
                    component->onTriggerExit(self, other);
                }
            }
        };
        notify(a, b, false);
        notify(b, a, true);
        if (_scene != session)
        {
            break;
        }
    }
}

void SimulationDelegate::update(float seconds)
{
    if (!_scene)
    {
        return;
    }
    if (!std::isfinite(seconds) || seconds < 0)
    {
        throw std::invalid_argument("Invalid simulation frame duration");
    }
    if (auto station = interaction().lock(); station && !enabledInScene(station->ownerNode(), _scene->rootNode()))
    {
        station->release();
    }
    if (_scene->_activePlayer.lock() && !_scene->activePlayer())
    {
        _scene->setActivePlayer(nullptr);
    }
    for (const auto& item : _participants)
    {
        item.component->simulationUpdate(seconds);
    }
    auto anchor = _suspensionAnchor.lock();
    auto* active = _scene->activePlayer();
    auto* occupied = active ? active->ownerNode() : anchor.get();
    occupied = occupied ? occupied->physicsDomainNode() : nullptr;
    const auto camera = _scene->mainCamera()->ownerNode()->worldPosition();
    constexpr int maxSteps = 8;
    const double globalStep = WorldSettings{}.stepSeconds;
    _globalElapsed += std::min<double>(seconds, maxSteps * globalStep);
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
        const bool globalDue = _globalElapsed >= globalStep;
        if (_batch.empty() && !globalDue)
        {
            break;
        }
        for (const auto& item : _participants)
        {
            if (item.domain == SIZE_MAX ? globalDue : _domains[item.domain].due)
            {
                item.component->beforePhysicsStep(item.domain == SIZE_MAX ?
                    float(globalStep) : world(item.domain).stepSeconds());
            }
        }
        for (auto& character : _characters)
        {
            if (_domains[character.domain].due)
            {
                auto intent = character.node->getComponent<Controller>()->consumeIntent();
                character.command = glm::vec3(intent.velocity.x, 0, intent.velocity.y);
                world(character.domain).setCharacterIntent(character.handle, intent);
            }
        }
        if (!_batch.empty())
        {
            prepareContacts(false);
            _jobs->solve(_batch);
            collectContacts();
        }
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
        for (const auto& item : _participants)
        {
            if (item.domain == SIZE_MAX ? globalDue : _domains[item.domain].due)
            {
                item.component->afterPhysicsStep(item.domain == SIZE_MAX ?
                    float(globalStep) : world(item.domain).stepSeconds());
            }
        }
        if (globalDue)
        {
            _globalElapsed -= globalStep;
        }
    }
    // Resolve exits before moving the character. A new entry starts at its exact
    // contact pose and advances on the next frame, after physics publication.
    auto station = interaction().lock();
    dispatchContacts();
    if (station && _scene && interaction().lock() == station)
    {
        station->advance(seconds);
    }
}

}
