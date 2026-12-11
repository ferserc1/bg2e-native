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

#include <bg2e/ui/ActionDefinition.hpp>
#include <bg2e/ui/UserInterface.hpp>

#include <algorithm>
#include <stdexcept>

namespace bg2e::ui {

const std::string& ActionDefinition::menuText() const
{
    if (menuLabel.empty() && toolLabel.empty())
    {
        throw std::invalid_argument("Action '" + id + "' requires a menu label or a toolbar label");
    }
    return menuLabel.empty() ? toolLabel : menuLabel;
}

const std::string& ActionDefinition::toolText() const
{
    return toolLabel.empty() ? menuText() : toolLabel;
}

std::string ActionDefinition::displayLabel() const
{
    auto text = dynamicLabel ? dynamicLabel() : std::string{};
    return text.empty() ? menuText() : text;
}

bool ActionDefinition::isEnabled() const
{
    return execute && (!enabled || enabled());
}

bool ActionDefinition::isChecked() const
{
    return checked && checked();
}

void ActionDefinition::invoke() const
{
    if (isEnabled())
    {
        execute();
    }
}

void ActionDefinition::registerShortcut(app::Shortcuts& shortcuts,
    const std::shared_ptr<const ActionDefinition>& action)
{
    if (!action || action->shortcut.key == app::KeyEvent::KeyUnknown)
    {
        return;
    }

    auto& registered = shortcuts._registeredActions;
    std::erase_if(registered, [](const auto& entry)
    {
        return entry.expired();
    });
    if (std::ranges::any_of(registered, [&](const auto& entry)
    {
        return entry.lock() == action;
    }))
    {
        return;
    }

    auto shortcut = action->shortcut;
    shortcut.handler = [weakAction = std::weak_ptr<const ActionDefinition>(action),
                           allowText = shortcut.allowInTextInput]
    {
        if (const auto definition = weakAction.lock(); definition &&
            (allowText || !UserInterface::textInputActive()))
        {
            definition->invoke();
        }
    };
    registered.reserve(registered.size() + 1);
    shortcuts.addShortcutMapper(shortcut);
    registered.emplace_back(action);
}

}
