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

#include "NodeCommands.hpp"

#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace bg2e_composer::command::scene {
using namespace bg2e::app;

SetSceneChoice::SetSceneChoice(std::weak_ptr<bg2e::scene::Node> root,
    std::weak_ptr<bg2e::scene::Node> target, SceneChoice choice)
    : _root(std::move(root)), _after{choice, std::move(target)},
      _info{choice == SceneChoice::MainCamera ? "Set main camera" : "Set main player", "scene.selection"}
{
}

const CommandInfo& SetSceneChoice::info() const noexcept
{
    return _info;
}

CommandMemory SetSceneChoice::memory() const
{
    return {sizeof(*this) + _info.name.capacity() + _info.category.capacity(), {}};
}

CommandResult SetSceneChoice::apply(const Selection& selection, bool capture) noexcept
{
    using bg2e::scene::PlayerControllerComponent;
    auto root = _root.lock();
    auto* scene = root ? root->scene() : nullptr;
    if (!scene || scene->isSimulating())
    {
        return {CommandStatus::Rejected, "Scene is no longer editable"};
    }
    try
    {
        auto node = selection.node.lock();
        const bool camera = selection.choice == SceneChoice::MainCamera;
        if (camera || selection.choice == SceneChoice::MainPlayer)
        {
            auto* ancestor = node.get();
            while (ancestor && ancestor != root.get() && (!camera || ancestor->enabled()))
            {
                ancestor = ancestor->parent();
            }
            if (ancestor != root.get() ||
                (camera && (!root->enabled() || !node->camera() || !node->camera()->projection())) ||
                (!camera && !node->getComponent<PlayerControllerComponent>()))
            {
                return {CommandStatus::Rejected, "Scene selection is no longer available"};
            }
        }
        if (capture)
        {
            if (camera)
            {
                _before = {SceneChoice::MainCamera, scene->configuredMainCamera()->ownerNode()->shared_from_this()};
            }
            else if (scene->hasPlayerSelection())
            {
                auto* player = scene->mainPlayer();
                _before = player ? Selection{SceneChoice::MainPlayer, player->ownerNode()->shared_from_this()}
                                 : Selection{SceneChoice::NoPlayer, {}};
            }
            if (_before.choice == selection.choice && _before.node.lock() == node)
            {
                return {};
            }
        }
        switch (selection.choice)
        {
            case SceneChoice::MainCamera:
                scene->setMainCamera(node->camera());
                break;
            case SceneChoice::MainPlayer:
                scene->setMainPlayer(node->getComponent<PlayerControllerComponent>());
                break;
            case SceneChoice::NoPlayer:
                scene->setMainPlayer(nullptr);
                break;
            case SceneChoice::AutomaticPlayer:
                scene->resetMainPlayerSelection();
                break;
        }
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        return {CommandStatus::Failed, "Could not update scene selection"};
    }
}

CommandResult SetSceneChoice::execute() noexcept
{
    const auto result = apply(_after, true);
    _captured = result.status == CommandStatus::Applied;
    return result;
}

CommandResult SetSceneChoice::undo() noexcept
{
    return _captured ? apply(_before, false) : CommandResult{CommandStatus::Rejected, "Selection has not executed"};
}

CommandResult SetSceneChoice::redo() noexcept
{
    return _captured ? apply(_after, false) : CommandResult{CommandStatus::Rejected, "Selection has not executed"};
}

RenameNode::RenameNode(std::weak_ptr<bg2e::scene::Node> target, std::string name)
    : _target(std::move(target)), _after(std::move(name))
{
}

const CommandInfo& RenameNode::info() const noexcept
{
    return _info;
}

CommandMemory RenameNode::memory() const
{
    const auto node = _target.lock();
    const auto beforeBytes = node ? node->name().capacity() : _before.capacity();
    return {sizeof(*this) + std::max(beforeBytes, _before.capacity()) + _after.capacity(), {}};
}

CommandResult RenameNode::execute() noexcept
{
    auto node = _target.lock();
    if (!node)
    {
        return {CommandStatus::Rejected, "Rename target no longer exists"};
    }
    try
    {
        // Capture only at execution, after the dispatch guard validated identity.
        _before = node->name();
        _captured = true;
    }
    catch (...)
    {
        return {CommandStatus::Failed, "Could not capture node name"};
    }
    return assign(_after);
}

CommandResult RenameNode::assign(const std::string& name) noexcept
{
    auto node = _target.lock();
    if (!node)
    {
        return {CommandStatus::Rejected, "Rename target no longer exists"};
    }
    if (node->name() == name)
    {
        return {};
    }
    try
    {
        // std::string assignment preserves the old value on allocation failure.
        node->setName(name);
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        return {CommandStatus::Failed, "Node name assignment failed"};
    }
}

CommandResult RenameNode::undo() noexcept
{
    return _captured ? assign(_before) : CommandResult{CommandStatus::Rejected, "Rename has not executed"};
}

CommandResult RenameNode::redo() noexcept
{
    return _captured ? assign(_after) : CommandResult{CommandStatus::Rejected, "Rename has not executed"};
}

SetNodeEnabled::SetNodeEnabled(std::weak_ptr<StageScene> stage,
    std::weak_ptr<bg2e::scene::Node> target, bool enabled)
    : _stage(std::move(stage)), _target(std::move(target)), _after(enabled)
{
}

const CommandInfo& SetNodeEnabled::info() const noexcept
{
    return _info;
}

CommandMemory SetNodeEnabled::memory() const
{
    auto stage = _stage.lock();
    const auto bytes = stage ? stage->editingStateBytes() : 0;
    if (bytes > (std::numeric_limits<size_t>::max() - sizeof(*this)) / 4)
    {
        throw std::length_error("Enabled-state snapshot size overflow");
    }
    return {sizeof(*this) + 4 * bytes, {}};
}

CommandResult SetNodeEnabled::execute() noexcept
{
    auto stage = _stage.lock();
    auto node = _target.lock();
    if (!stage || !node)
    {
        return {CommandStatus::Rejected, "Enabled-state target no longer exists"};
    }
    if (node->enabled() == _after)
    {
        return {};
    }
    try
    {
        _beforeState = stage->editingState();
        _before = node->enabled();
        _captured = true;
    }
    catch (...)
    {
        return {CommandStatus::Failed, "Could not capture scene references"};
    }
    node->setEnabled(_after);
    try
    {
        stage->validateEditingGraph(false);
        stage->refreshCamera(true); // Never replace retained controller identities.
        if (node->enabled() != _after)
        {
            throw std::invalid_argument("The requested enabled state exceeds the light limit");
        }
        _afterState = stage->editingState();
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        node->setEnabled(_before);
        try
        {
            stage->restoreEditingState(_beforeState);
        }
        catch (...)
        {
            return {CommandStatus::Faulted, "Enabled-state recovery failed"};
        }
        return {CommandStatus::Failed, "Enabled state violates scene constraints or preparation failed"};
    }
}

CommandResult SetNodeEnabled::restore(bool enabled, const StageScene::EditingState& state) noexcept
{
    auto stage = _stage.lock();
    auto node = _target.lock();
    if (!_captured || !stage || !node)
    {
        return {CommandStatus::Rejected, "Enabled-state snapshot is stale"};
    }
    const auto previous = node->enabled();
    StageScene::EditingState recovery;
    try
    {
        recovery = stage->editingState();
    }
    catch (...)
    {
        return {CommandStatus::Failed, "Could not prepare enabled-state restoration"};
    }
    node->setEnabled(enabled);
    try
    {
        stage->validateEditingGraph(false);
        stage->restoreEditingState(state);
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        node->setEnabled(previous);
        try
        {
            stage->restoreEditingState(recovery);
        }
        catch (...)
        {
            return {CommandStatus::Faulted, "Enabled-state replay recovery failed"};
        }
        return {CommandStatus::Failed, "Could not restore enabled state"};
    }
}

CommandResult SetNodeEnabled::undo() noexcept
{
    return restore(_before, _beforeState);
}

CommandResult SetNodeEnabled::redo() noexcept
{
    return restore(_after, _afterState);
}

}
