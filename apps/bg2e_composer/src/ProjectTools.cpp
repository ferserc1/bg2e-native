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

#include "ProjectTools.hpp"
#include "AppDelegate.hpp"

#include <bg2e/ui/Group.hpp>
#include <bg2e/ui/Text.hpp>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace bg2e_composer {

void ProjectTools::addComponentTool(ComponentTool tool)
{
    if (!tool)
    {
        throw std::invalid_argument("Missing component tool");
    }
    _tools.push_back(std::move(tool));
}

void ProjectTools::draw(const std::shared_ptr<AppDelegate>& delegate, bg2e::scene::Node& node) const
{
    using namespace bg2e::app;
    if (_tools.empty() || delegate->_simulation || !delegate->document())
    {
        return;
    }
    const auto generation = delegate->document()->generation;
    const auto components = node.orderedComponents();
    for (const auto& component : components)
    {
        // History validates the original attachment, independently of later selection.
        const auto valid = [weak = std::weak_ptr(delegate), target = std::weak_ptr(component),
            parent = node.weak_from_this(), generation]
        {
            auto owner = weak.lock();
            auto live = target.lock();
            auto original = parent.lock();
            if (!owner || owner->_simulation || !owner->document() ||
                owner->document()->generation != generation || !live || !original ||
                live->ownerNode() != original.get())
            {
                return false;
            }
            const auto& members = original->orderedComponents();
            return std::find(members.begin(), members.end(), live) != members.end() &&
                (owner->stage()->contains(original.get()) || owner->stage()->fillLightNode() == original);
        };
        int index = 0;
        for (const auto& tool : _tools)
        {
            // A retained copy of submit must expire when the drawing callback returns.
            auto scope = std::make_shared<int>(0);
            const SubmitToolCommand submit = [weak = std::weak_ptr(delegate), valid,
                parent = node.weak_from_this(), active = std::weak_ptr(scope)](std::unique_ptr<Command> edit,
                    command::Boundary boundary, command::Effects effects) -> CommandResult
            {
                auto owner = weak.lock();
                if (active.expired() || !owner || !valid() || owner->sceneLoading() ||
                    owner->_pendingIo || owner->_imports.busy() || !owner->selection() ||
                    owner->selection()->selectedNode() != parent.lock().get() ||
                    !owner->document()->commands || !owner->settleEditDrafts() || !valid())
                {
                    return {CommandStatus::Rejected, "Project tool is no longer active"};
                }
                auto commands = owner->document()->commands;
                auto result = commands->submit(std::move(edit), boundary, effects, valid);
                commands->pump();
                owner->requestSceneFrame();
                return result;
            };
            bg2e::ui::Group::pushId("project/" + component->typeName() + "/" + std::to_string(index++));
            try
            {
                tool(component, submit);
            }
            catch (const std::exception& error)
            {
                bg2e::ui::Text::text(error.what());
            }
            catch (...)
            {
                bg2e::ui::Text::text("Component tool failed");
            }
            bg2e::ui::Group::popId();
        }
    }
}

}
