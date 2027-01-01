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

#include <bg2e/scene/PrimitiveDrawableComponent.hpp>
#include <bg2e/db/detail/PrefabOperation.hpp>
#include <bg2e/scene/ComponentEditing.hpp>
#include <bg2e/manipulation/SelectableComponent.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/TriggerBaseComponent.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/drawable_resources.hpp>

#include <algorithm>
#include <stdexcept>
#include <typeinfo>
#include <unordered_set>
#include <utility>

namespace bg2e::scene::editing {
namespace {

using namespace bg2e::app;
using Components = std::vector<std::shared_ptr<Component>>;
using Nodes = std::vector<std::shared_ptr<Node>>;

void requireSupported(const Component& component)
{
    if (!supportsComponent(component))
    {
        throw std::invalid_argument("Unsupported editable component: " + component.typeName());
    }
}

void requireStopped(Node& node)
{
    if (auto* scene = node.scene(); scene && scene->isSimulating())
    {
        throw std::invalid_argument("Cannot edit a running simulation");
    }
}

template<class T>
DrawableResourceRetention retain(const T& target)
{
    auto retained = retainDrawableResources(target, draw::DrawableUse::History, "structural-edit");
    if (!retained.diagnostic.ok())
    {
        throw std::runtime_error(retained.diagnostic.message);
    }
    return retained;
}

void validateMembers(const Node& node)
{
    std::unordered_set<std::string> types;
    for (const auto& member : node.orderedComponents())
    {
        if (!member || member->ownerNode() != &node)
        {
            throw std::invalid_argument("Invalid component ownership on " + node.name());
        }
        const auto name = member->typeName();
        if (name.empty() || !types.insert(name).second)
        {
            throw std::invalid_argument("Invalid or duplicate component type: " + name);
        }
        if (!dynamic_cast<GeometryBuilderComponent*>(member.get()))
        {
            requireSupported(*member);
        }
    }
}

void validateMembership(Node& node, const Component& changed)
{
    validateMembers(node);
    if (auto* builder = node.getComponent<GeometryBuilderComponent>())
    {
        if (builder->colliderOutput() == &changed)
        {
            throw std::invalid_argument("Change the generated collider through its builder");
        }
        // Physics settings and plugin behavior leave the builder's output intact.
        if (!isEditableComponent(changed.typeName()) && !dynamic_cast<const TriggerBaseComponent*>(&changed) &&
            !dynamic_cast<const ColliderComponent*>(&changed) && !dynamic_cast<const RigidBodyComponent*>(&changed) &&
            !dynamic_cast<const CharacterControllerComponent*>(&changed) &&
            !dynamic_cast<const PlayerControllerComponent*>(&changed) &&
            !dynamic_cast<const PhysicsDomainComponent*>(&changed))
        {
            throw std::invalid_argument("Unsupported builder membership edit: " + changed.typeName());
        }
    }
}

class Membership final : public Command {
public:
    Membership(std::weak_ptr<Node> node, std::shared_ptr<Component> old, std::shared_ptr<Component> next)
        : _node(std::move(node)), _old(std::move(old)), _next(std::move(next))
    {
        if (_old == _next)
        {
            throw std::invalid_argument("Membership requires distinct original and replacement components");
        }
        if (_old)
        {
            requireSupported(*_old);
        }
        if (_next)
        {
            requireSupported(*_next);
        }
        if (auto owner = _node.lock())
        {
            validateMembership(*owner, _old ? *_old : *_next);
        }
    }

    const CommandInfo& info() const noexcept override
    {
        return _info;
    }

    CommandResult execute() noexcept override
    {
        return apply(true, true);
    }

    CommandResult undo() noexcept override
    {
        return apply(false, false);
    }

    CommandResult redo() noexcept override
    {
        return apply(true, false);
    }

private:
    CommandInfo _info{"Edit component membership", "component.membership"};
    std::weak_ptr<Node> _node;
    std::vector<DrawableResourceRetention> _leases;
    std::shared_ptr<Component> _old, _next;
    Components _before, _after;
    bool _captured = false;
    bool _applied = false;

    void prepare(Node& node)
    {
        _before = node.orderedComponents();
        _after = _before;
        const auto old = std::find(_after.begin(), _after.end(), _old);
        if (_old && (old == _after.end() || _old->ownerNode() != &node))
        {
            throw std::invalid_argument("Original component is no longer attached");
        }
        if (_next)
        {
            const auto& next = *_next;
            const auto name = next.typeName();
            if (next.ownerNode() || name.empty())
            {
                throw std::invalid_argument("Expected a detached component: " + name);
            }
            for (const auto& item : _before)
            {
                const auto& current = *item;
                if (item == _old)
                {
                    const bool conversion = typeid(current) == typeid(PrimitiveDrawableComponent) &&
                        typeid(next) == typeid(DrawableComponent);
                    if (!conversion && (typeid(current) != typeid(next) || current.typeName() != name))
                    {
                        throw std::invalid_argument("Replacement type changed: " + name);
                    }
                }
                else if (current.typeName() == name || typeid(current) == typeid(next))
                {
                    throw std::invalid_argument("Duplicate component: " + name);
                }
            }
        }
        _leases.clear();
        if (_old)
        {
            _leases.push_back(retain(*_old));
        }
        if (_next)
        {
            _leases.push_back(retain(*_next));
        }
        if (_old && _next)
        {
            *old = _next;
            if (dynamic_cast<PrimitiveDrawableComponent*>(_old.get()))
            {
                // Keep the original pick IDs alive for earlier material and selection commands.
                for (auto& item : _after)
                {
                    if (dynamic_cast<manipulation::SelectableComponent*>(item.get()))
                    {
                        item = item->clone();
                    }
                }
            }
        }
        else if (_old)
        {
            _after.erase(old);
        }
        else
        {
            const auto position = std::find_if(_after.begin(), _after.end(), [&](const auto& item)
            {
                return item->priority() < _next->priority();
            });
            _after.insert(position, _next);
        }
    }

    CommandResult apply(bool forward, bool initial) noexcept
    {
        auto node = _node.lock();
        if (!node || initial == _captured || forward == _applied)
        {
            return {CommandStatus::Rejected, "Stale component operation"};
        }
        const auto& previous = forward ? _before : _after;
        const auto& desired = forward ? _after : _before;
        const auto& detached = forward ? _next : _old;
        const auto priority = _next ? _next->priority() : 0;
        const bool ignored = _next && _next->ignoreSerialization();
        try
        {
            requireStopped(*node);
            validateMembership(*node, _old ? *_old : *_next);
            if (detached)
            {
                requireSupported(*detached);
                if (detached->ownerNode())
                {
                    return {CommandStatus::Rejected, "Component already belongs to a node"};
                }
            }
            if (initial)
            {
                prepare(*node);
            }
            for (const auto& member : desired)
            {
                if (auto* primitive = dynamic_cast<PrimitiveDrawableComponent*>(member.get()))
                {
                    for (const auto& other : desired)
                    {
                        if (primitive->checkCompatibility(*other))
                        {
                            return {CommandStatus::Rejected, "A procedural primitive requires exclusive scene geometry"};
                        }
                    }
                }
            }
            if (node->orderedComponents() != previous)
            {
                return {CommandStatus::Rejected, "Component order or identity changed"};
            }
        }
        catch (...)
        {
            return {CommandStatus::Rejected, "Invalid component placement"};
        }
        try
        {
            if (initial && _old && _next)
            {
                _next->setPriority(_old->priority());
                _next->setIgnoreSerialization(_old->ignoreSerialization());
            }
            node->setComponentsOrdered(desired);
            if (node->orderedComponents() != desired)
            {
                throw std::logic_error("Unexpected component order after attachment");
            }
            _captured = true;
            _applied = forward;
            return {CommandStatus::Applied, {}};
        }
        catch (...)
        {
            try
            {
                // A didAdd/didRemove callback can throw after ownership changed.
                if (node->orderedComponents() != previous)
                {
                    node->setComponentsOrdered(previous);
                }
                if (initial && _next)
                {
                    _next->setPriority(priority);
                    _next->setIgnoreSerialization(ignored);
                }
                if (node->orderedComponents() != previous)
                {
                    return {CommandStatus::Faulted, "Component order recovery failed"};
                }
            }
            catch (...)
            {
                return {CommandStatus::Faulted, "Component membership recovery failed"};
            }
            return {CommandStatus::Failed, "Component membership restored after failure"};
        }
    }
};

class Branches final : public Command {
public:
    Branches(NodeEdit operation, Nodes targets, std::weak_ptr<Node> destination, std::shared_ptr<Node> replaced)
        : _operation(operation), _destination(std::move(destination)), _replaced(std::move(replaced))
    {
        if (_operation != NodeEdit::Insert && _operation != NodeEdit::Remove &&
            _operation != NodeEdit::Reparent && _operation != NodeEdit::Replace)
        {
            throw std::invalid_argument("Unknown branch edit");
        }
        if ((_operation == NodeEdit::Replace) != bool(_replaced) ||
            (_replaced && targets.size() != 1))
        {
            throw std::invalid_argument("Branch replacement requires one original and one candidate");
        }
        std::unordered_set<Node*> selected;
        for (const auto& target : targets)
        {
            if (!target)
            {
                throw std::invalid_argument("Missing branch target");
            }
            selected.insert(target.get());
        }
        std::unordered_set<Node*> seen;
        for (auto& target : targets)
        {
            if (!seen.insert(target.get()).second)
            {
                continue;
            }
            auto* parent = target->parent();
            while (parent && !selected.contains(parent))
            {
                parent = parent->parent();
            }
            if (!parent)
            {
                validateBranch(*target);
                _targets.push_back(std::move(target));
            }
        }
        if (_replaced)
        {
            validateBranch(*_replaced);
        }
    }

    const CommandInfo& info() const noexcept override
    {
        return _info;
    }

    CommandResult execute() noexcept override
    {
        if (_captured)
        {
            return {CommandStatus::Rejected, "Branch command already executed"};
        }
        try
        {
            if (_targets.empty() || !prepare())
            {
                return {};
            }
            return publish(true);
        }
        catch (...)
        {
            return {CommandStatus::Rejected, "Invalid branch placement"};
        }
    }

    CommandResult undo() noexcept override
    {
        return publish(false);
    }

    CommandResult redo() noexcept override
    {
        if (!_captured)
        {
            return {CommandStatus::Rejected, "Branch command has no snapshot"};
        }
        return publish(true);
    }

private:
    struct Placement {
        std::weak_ptr<Node> parent;
        std::vector<std::weak_ptr<Node>> before, after;
    };

    CommandInfo _info{"Edit scene structure", "scene.structure"};
    NodeEdit _operation;
    std::weak_ptr<Node> _destination;
    std::vector<DrawableResourceRetention> _leases;
    std::shared_ptr<Node> _replaced;
    Nodes _targets;
    std::vector<Placement> _placements;
    bool _captured = false;
    bool _applied = false;

    void remember(const std::shared_ptr<Node>& parent)
    {
        if (std::none_of(_placements.begin(), _placements.end(), [&](const auto& entry)
        {
            return entry.parent.lock() == parent;
        }))
        {
            const auto& children = parent->children();
            Placement placement;
            placement.parent = parent;
            placement.before.assign(children.begin(), children.end());
            placement.after = placement.before;
            _placements.push_back(std::move(placement));
        }
    }

    bool prepare()
    {
        _placements.clear();
        _leases.clear();
        auto destination = _destination.lock();
        if (_operation != NodeEdit::Remove)
        {
            if (!destination)
            {
                throw std::invalid_argument("Missing branch destination");
            }
            remember(destination);
        }
        if (_replaced)
        {
            if (_replaced->parent() != destination.get())
            {
                throw std::invalid_argument("Replacement parent changed");
            }
            _leases.push_back(retain(*_replaced));
        }
        std::unordered_set<Node*> moving;
        bool changed = false;
        for (const auto& target : _targets)
        {
            if (_operation == NodeEdit::Insert || _operation == NodeEdit::Replace)
            {
                if (target->parent() || target->scene())
                {
                    throw std::invalid_argument("Expected a detached branch");
                }
            }
            else
            {
                auto* parent = target->parent();
                if (!parent || (_operation == NodeEdit::Reparent &&
                    target->sceneRoot() != destination->sceneRoot()))
                {
                    throw std::invalid_argument("Invalid branch parent or cross-document move");
                }
                const auto& siblings = parent->children();
                if (std::find(siblings.begin(), siblings.end(), target) == siblings.end())
                {
                    throw std::invalid_argument("Branch is missing from its parent");
                }
                remember(parent->shared_from_this());
            }
            changed = changed || target->parent() != destination.get();
            moving.insert(target.get());
            _leases.push_back(retain(*target));
        }
        if (_operation == NodeEdit::Reparent && !changed)
        {
            return false;
        }
        for (auto& entry : _placements)
        {
            if (_replaced)
            {
                auto position = std::find_if(entry.after.begin(), entry.after.end(), [&](const auto& child)
                {
                    return child.lock() == _replaced;
                });
                if (position == entry.after.end())
                {
                    throw std::invalid_argument("Original branch is missing");
                }
                *position = _targets.front();
                continue;
            }
            std::erase_if(entry.after, [&](const auto& child)
            {
                return moving.contains(child.lock().get());
            });
            if (_operation != NodeEdit::Remove && entry.parent.lock() == destination)
            {
                entry.after.insert(entry.after.end(), _targets.begin(), _targets.end());
            }
        }
        return true;
    }

    CommandResult publish(bool forward) noexcept
    {
        if (_applied == forward)
        {
            return {CommandStatus::Rejected, "Stale branch operation"};
        }
        try
        {
            for (const auto& target : _targets)
            {
                validateBranch(*target);
            }
            if (_replaced)
            {
                validateBranch(*_replaced);
            }
            std::vector<Node::ChildList> lists;
            for (const auto& entry : _placements)
            {
                auto parent = entry.parent.lock();
                const auto& expected = forward ? entry.before : entry.after;
                const auto& desired = forward ? entry.after : entry.before;
                if (!parent || !std::equal(expected.begin(), expected.end(),
                    parent->children().begin(), parent->children().end(), [](const auto& saved, const auto& current)
                    {
                        return saved.lock() == current;
                    }))
                {
                    return {CommandStatus::Rejected, "Branch parent or sibling order changed"};
                }
                requireStopped(*parent);
                Node::ChildList list{parent, {}};
                for (const auto& child : desired)
                {
                    list.children.push_back(child.lock());
                }
                lists.push_back(std::move(list));
            }
            // Node validates all parentage and cycles before swapping any list.
            Node::setChildLists(std::move(lists));
            _captured = true;
            _applied = forward;
            return {CommandStatus::Applied, {}};
        }
        catch (...)
        {
            return {CommandStatus::Rejected, "Branch validation or placement failed"};
        }
    }
};

}

std::shared_ptr<Component> createComponent(const std::string& type)
{
    auto& registry = ComponentFactoryRegistry::get();
    if (!registry.contains(type) || (registry.owner(type) && !isEditableComponent(type)))
    {
        throw std::invalid_argument("Missing or runtime-only component: " + type);
    }
    std::shared_ptr<Component> result(registry.createDefault(type));
    if (!result || result->ownerNode() || result->typeName() != type)
    {
        throw std::invalid_argument("Invalid detached component factory result: " + type);
    }
    requireSupported(*result);
    return result;
}

std::shared_ptr<Component> cloneComponent(const Component& source)
{
    auto copy = source.clone();
    const auto* instance = copy.get();
    if (!instance || instance == &source || instance->ownerNode() || typeid(*instance) != typeid(source))
    {
        throw std::logic_error("Component clone must preserve its concrete type and return a detached independent instance: " + source.typeName());
    }
    copy->setPriority(source.priority());
    copy->setIgnoreSerialization(source.ignoreSerialization());
    return copy;
}

void validateBranch(const Node& root)
{
    if (typeid(root) != typeid(Node) && !db::detail::isBoundPrefabRoot(root))
    {
        throw std::invalid_argument("Unsupported custom node: " + root.name());
    }
    validateMembers(root);
    for (const auto& child : root.children())
    {
        if (!child || child->parent() != &root)
        {
            throw std::invalid_argument("Invalid child ownership on " + root.name());
        }
        validateBranch(*child);
    }
}

std::shared_ptr<Node> cloneBranch(const Node& source)
{
    validateBranch(source);
    auto copy = source.clone();
    validateBranch(*copy);
    return copy;
}

std::unique_ptr<app::Command> editMembership(std::weak_ptr<Node> node,
    std::shared_ptr<Component> original, std::shared_ptr<Component> replacement)
{
    return std::make_unique<Membership>(std::move(node), std::move(original), std::move(replacement));
}

std::unique_ptr<app::Command> editNodes(NodeEdit operation, std::vector<std::shared_ptr<Node>> targets,
    std::weak_ptr<Node> destination, std::shared_ptr<Node> replaced)
{
    return std::make_unique<Branches>(operation, std::move(targets), std::move(destination), std::move(replaced));
}

}
