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

#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/Scene.hpp>
#include "StructureCommands.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace bg2e_composer::command::scene {
using namespace bg2e::app;
using Node = bg2e::scene::Node;

EditNodes::EditNodes(std::shared_ptr<StageScene> stage,
    std::shared_ptr<bg2e::manipulation::SelectionManager> selection, NodeEdit operation,
    const std::vector<std::shared_ptr<Node>>& targets, std::weak_ptr<Node> destination, std::string label,
    std::shared_ptr<Node> replaced, bool selectInserted)
    : _stage(stage), _selection(selection), _operation(operation), _destination(std::move(destination)),
      _selectInserted(selectInserted), _info{label.empty() ? "Edit scene structure" : std::move(label), "scene.structure"}
{
    _placement = bg2e::scene::editing::editNodes(operation, targets, _destination, replaced);
    if (operation == NodeEdit::Replace)
    {
        _replaced = stage->retainForCommand(replaced);
    }
    std::set<Node*> seen;
    for (const auto& node : targets)
    {
        if (!node || !seen.insert(node.get()).second)
        {
            continue;
        }
        if (std::any_of(targets.begin(), targets.end(), [&](const auto& other)
        {
            for (auto* parent = node->parent(); parent; parent = parent->parent())
            {
                if (parent == other.get())
                {
                    return true;
                }
            }
            return false;
        }))
        {
            continue; // One user action, only topmost selected branches.
        }
        _targets.push_back(stage->retainForCommand(node));
    }
}

const CommandInfo& EditNodes::info() const noexcept
{
    return _info;
}

CommandResult EditNodes::publish(bool forward, bool& published)
{
    auto stage = _stage.lock();
    for (const auto& weak : _parents)
    {
        auto parent = weak.lock();
        if (!stage || !parent || !stage->contains(parent.get()))
        {
            return {CommandStatus::Rejected, "Structural parent is no longer in the document"};
        }
    }
    const auto result = !forward ? _placement->undo() :
        _captured ? _placement->redo() : _placement->execute();
    if (result.status == CommandStatus::Applied)
    {
        published = true;
        for (const auto& transfer : _transfers)
        {
            transfer.apply(forward);
        }
    }
    return result;
}

CommandResult EditNodes::execute() noexcept
{
    auto stage = _stage.lock();
    auto selection = _selection.lock();
    if (!stage || !selection || _targets.empty())
    {
        return {CommandStatus::NoOp, {}};
    }
    bool published = false;
    try
    {
        auto destination = _destination.lock();
        if (_operation != NodeEdit::Remove && (!destination || !stage->contains(destination.get())))
        {
            return {CommandStatus::Rejected, "Choose a current scene destination"};
        }
        if (_operation == NodeEdit::Replace && (!_replaced ||
            !stage->contains(_replaced->node.get()) || _replaced->node == stage->document().root ||
            _replaced->node->parent() != destination.get()))
        {
            return {CommandStatus::Rejected, "Reimport target or parent changed"};
        }
        // The branch may have changed since queue admission.
        if (_replaced)
        {
            _replaced->refreshResources();
        }
        for (const auto& target : _targets)
        {
            target->refreshResources();
        }
        _transfers.clear();
        if (_operation == NodeEdit::Reparent)
        {
            _transfers.reserve(_targets.size());
        }
        _parents.clear();
        if (destination)
        {
            _parents.push_back(destination);
        }
        for (const auto& target : _targets)
        {
            auto node = target->node;
            if (_operation == NodeEdit::Insert || _operation == NodeEdit::Replace)
            {
                if (node->parent() || node->scene())
                {
                    return {CommandStatus::Rejected, "Insertion requires detached candidates"};
                }
            }
            else
            {
                if (!stage->contains(node.get()) || node == stage->document().root || !node->parent())
                {
                    return {CommandStatus::Rejected, "Keep the document root and choose current scene branches"};
                }
                if (_operation == NodeEdit::Remove)
                {
                    for (auto* camera = stage->camera()->ownerNode(); camera; camera = camera->parent())
                    {
                        if (camera == node.get())
                        {
                            return {CommandStatus::Rejected, "Cannot remove the active camera branch"};
                        }
                    }
                }
                _parents.push_back(node->parent()->shared_from_this());
            }
            if (_operation == NodeEdit::Reparent)
            {
                if (node->parent() != destination.get() && node->getComponent<bg2e::scene::RigidBodyComponent>())
                {
                    auto* sourceDomain = node->physicsDomain();
                    auto* targetDomain = destination->physicsDomain();
                    if (sourceDomain && targetDomain && sourceDomain != targetDomain)
                    {
                        const auto matrix = targetDomain->relativeMatrix(destination.get());
                        const auto determinant = glm::determinant(glm::mat3(matrix));
                        if (!std::isfinite(determinant) || determinant == 0)
                        {
                            return {CommandStatus::Rejected, "The destination parent has a singular transform"};
                        }
                        _transfers.emplace_back(node, *destination);
                    }
                }
            }
        }
        _beforeState = stage->editingState();
        auto* scene = stage->sceneObject();
        const bool automaticPlayer = _preservePlayer && _operation == NodeEdit::Insert && !_beforeState.explicitPlayer;
        auto* previousPlayer = automaticPlayer ? scene->mainPlayer() : nullptr;
        _beforeSelection = selection->captureSelection();
        const auto result = publish(true, published);
        if (result.status != CommandStatus::Applied)
        {
            return result;
        }
        // A sole enabled player is selected implicitly. Pin the old result
        // only if insertion changed it, including an originally empty result.
        if (automaticPlayer && scene->mainPlayer() != previousPlayer)
        {
            scene->setMainPlayer(previousPlayer);
        }
        stage->validateEditingGraph(false);
        stage->refreshCamera(true);
        _afterState = stage->editingState();
        auto nextSelection = _beforeSelection;
        if (_selectInserted && _operation == NodeEdit::Insert)
        {
            nextSelection.items.clear();
            nextSelection.nodes = {_targets.front()->node};
        }
        selection->restoreSelection(nextSelection, [stage](auto* node)
        {
            return stage->contains(node) || node == stage->fillLightNode().get();
        });
        _afterSelection = selection->captureSelection();
        _captured = true;
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        if (published)
        {
            try
            {
                if (publish(false, published).status != CommandStatus::Applied)
                {
                    return {CommandStatus::Faulted, "Structural compensation failed"};
                }
                stage->restoreEditingState(_beforeState);
                selection->restoreSelection(_beforeSelection, [stage](auto* node)
                {
                    return stage->contains(node) || node == stage->fillLightNode().get();
                });
            }
            catch (...)
            {
                return {CommandStatus::Faulted, "Structural edit recovery failed"};
            }
        }
        return {CommandStatus::Failed, "Structural edit rejected; original placement retained"};
    }
}

CommandResult EditNodes::restore(bool forward) noexcept
{
    auto stage = _stage.lock();
    auto selection = _selection.lock();
    if (!_captured || !stage || !selection)
    {
        return {CommandStatus::Rejected, "Structural snapshot is stale"};
    }
    bool published = false;
    try
    {
        const auto result = publish(forward, published);
        if (result.status != CommandStatus::Applied)
        {
            return result;
        }
        stage->validateEditingGraph(false);
        stage->restoreEditingState(forward ? _afterState : _beforeState);
        selection->restoreSelection(forward ? _afterSelection : _beforeSelection,
            [stage](auto* node)
            {
                return stage->contains(node) || node == stage->fillLightNode().get();
            });
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        if (published)
        {
            try
            {
                if (publish(!forward, published).status != CommandStatus::Applied)
                {
                    return {CommandStatus::Faulted, "Structural compensation failed"};
                }
                stage->restoreEditingState(forward ? _beforeState : _afterState);
                selection->restoreSelection(forward ? _beforeSelection : _afterSelection,
                    [stage](auto* node)
                    {
                        return stage->contains(node) || node == stage->fillLightNode().get();
                    });
            }
            catch (...)
            {
                return {CommandStatus::Faulted, "Structural replay recovery failed"};
            }
        }
        return {CommandStatus::Failed, "Could not restore structural placement"};
    }
}

CommandResult EditNodes::undo() noexcept
{
    return restore(false);
}

CommandResult EditNodes::redo() noexcept
{
    return restore(true);
}

}
