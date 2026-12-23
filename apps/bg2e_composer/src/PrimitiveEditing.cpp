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

#include "AppDelegate.hpp"
#include "command/component/ComponentCommands.hpp"

namespace bg2e_composer {
namespace {

using namespace bg2e::app;
using Primitive = bg2e::scene::PrimitiveDrawableComponent;
using Parameters = bg2e::scene::PrimitiveParameters;

class EditPrimitive final : public Command {
  public:
    EditPrimitive(const std::shared_ptr<StageScene>& stage,
        const std::shared_ptr<bg2e::manipulation::SelectionManager>& selection,
        const std::shared_ptr<Primitive>& primitive, const Parameters& proposed)
        : _stage(stage), _selection(selection), _target(primitive), _before(primitive->parameters()), _after(proposed)
    {
        if (_before.type != _after.type)
        {
            _info.name = "Change primitive type";
        }
    }

    const CommandInfo& info() const noexcept override
    {
        return _info;
    }

    CommandResult execute() noexcept override
    try
    {
        if (_before.type == _after.type)
        {
            return apply(_before, _after);
        }
        const auto stage = _stage.lock();
        const auto target = _target.lock();
        const auto selection = _selection.lock();
        if (!stage || !selection || !target || !stage->contains(target->ownerNode()) ||
            target->parameters() != _before)
        {
            return {CommandStatus::Rejected, "Primitive is no longer available"};
        }
        const auto cache = target->ownerNode()->drawableCacheContext();
        if (!cache || !cache->active())
        {
            return {CommandStatus::Rejected, "Primitive draw context is unavailable"};
        }
        // Keep both appearances and pick identities for history across topology changes.
        auto next = std::static_pointer_cast<Primitive>(target->clone());
        if (!next->setParameters(_after) || !next->prepareResources(cache->engine()))
        {
            return {CommandStatus::Failed, "Could not prepare the new primitive"};
        }
        _replacement = std::make_unique<command::component::EditMembership>(
            stage, selection, target->ownerNode()->weak_from_this(), target, next);
        return _replacement->execute();
    }
    catch (...)
    {
        return {CommandStatus::Failed, "Could not change primitive type"};
    }

    CommandResult undo() noexcept override
    {
        return _replacement ? _replacement->undo() : apply(_after, _before);
    }

    CommandResult redo() noexcept override
    {
        return _replacement ? _replacement->redo() : apply(_before, _after);
    }

  private:
    std::weak_ptr<StageScene> _stage;
    std::weak_ptr<bg2e::manipulation::SelectionManager> _selection;
    std::weak_ptr<Primitive> _target;
    Parameters _before, _after;
    std::unique_ptr<command::component::EditMembership> _replacement;
    CommandInfo _info{"Edit primitive", "primitive.parameters"};

    CommandResult apply(const Parameters& expected, const Parameters& value) noexcept
    {
        const auto stage = _stage.lock();
        const auto target = _target.lock();
        if (!stage || !target || !stage->contains(target->ownerNode()) || target->parameters() != expected)
        {
            return {CommandStatus::Rejected, "Primitive is no longer available"};
        }
        const auto cache = target->ownerNode()->drawableCacheContext();
        if (!cache || !cache->active() || !target->setParameters(value))
        {
            return {CommandStatus::Rejected, "Primitive parameters changed or are unavailable"};
        }
        if (target->resourcesDirty() && !target->prepareResources(cache->engine()))
        {
            target->setParameters(expected);
            return {CommandStatus::Failed, "Could not update primitive geometry"};
        }
        return {CommandStatus::Applied, {}};
    }
};

}

void AppDelegate::addProceduralPrimitive()
{
    NodeCreation creation;
    creation.name = "Procedural Primitive";
    creation.commandLabel = "Create procedural primitive";
    creation.configure = [this](bg2e::scene::Node& node) -> std::string
    {
        auto primitive = std::make_shared<Primitive>();
        node.addComponent(primitive);
        if (!primitive->prepareResources(*_engine))
        {
            return "Cannot create procedural geometry";
        }
        return {};
    };
    createSceneNode(std::move(creation));
}

bool AppDelegate::editPrimitive(std::shared_ptr<Primitive> primitive, const Parameters& parameters)
{
    if (!primitive || _simulation || !sceneResourceOperationAvailable() || !_stage->contains(primitive->ownerNode()))
    {
        return false;
    }
    if (!Primitive::valid(parameters))
    {
        _status = "Invalid primitive dimensions or subdivisions. Previous geometry retained.";
        return true;
    }
    if (parameters == primitive->parameters())
    {
        return true;
    }
    return submitSceneCommand(std::make_unique<EditPrimitive>(_stage, _selection, primitive, parameters),
        {.lightmapSources = true, .renderHistories = true, .tools = true, .selection = true}).accepted();
}

bool AppDelegate::canConvertPrimitive() const
{
    auto* node = _selection ? _selection->selectedNode() : nullptr;
    auto* primitive = node ? node->getComponent<Primitive>() : nullptr;
    return primitive && !_simulation && sceneResourceOperationAvailable() && _selection->selectedNodes().size() == 1 &&
        _stage->contains(node) && !primitive->resourcesDirty();
}

void AppDelegate::convertPrimitive()
{
    if (!canConvertPrimitive())
    {
        return;
    }
    queueSceneCommand([this, target = _selection->selectedNode()->weak_from_this()]() -> std::unique_ptr<bg2e::app::Command>
    {
        const auto node = target.lock();
        auto* primitive = node ? node->getComponent<Primitive>() : nullptr;
        const auto cache = node ? node->drawableCacheContext() : nullptr;
        if (!primitive || !_stage->contains(node.get()) || primitive->resourcesDirty() || !cache || !cache->active())
        {
            _status = "The selected primitive is no longer available";
            return {};
        }
        auto owner = std::make_shared<bg2e::scene::DrawableComponent>();
        auto registered = cache->registerProcedural(primitive->drawable()->clone(),
            node->name().empty() ? "Procedural Primitive" : node->name());
        if (!registered)
        {
            _status = registered.diagnostic.message;
            return {};
        }
        const auto bound = owner->rebindResource(*cache, registered.handle);
        if (!bound.ok())
        {
            _status = bound.message;
            (void)cache->unload(registered.handle);
            return {};
        }
        return std::make_unique<command::component::EditMembership>(_stage, _selection, node,
            primitive->shared_from_this(), owner);
    }, {.lightmapSources = true, .renderHistories = true, .sceneReferences = true, .tools = true, .selection = true});
}

}
