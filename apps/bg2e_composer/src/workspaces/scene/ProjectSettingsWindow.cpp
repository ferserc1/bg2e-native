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

#include "ProjectSettingsWindow.hpp"
#include "../../AppDelegate.hpp"

#include <bg2e/scene/Scene.hpp>
#include <bg2e/ui/Button.hpp>
#include <bg2e/ui/Text.hpp>
#include <bg2e/ui/Value.hpp>

#include <algorithm>

namespace bg2e_composer::workspaces::scene {

ProjectSettingsWindow::ProjectSettingsWindow()
{
    _window.setTitle("Project Settings");
    _window.setSize(480, 300);
    _window.close();
}

void ProjectSettingsWindow::open()
{
    _window.open();
    _name.clear();
    _validation.clear();
    _status.clear();
    if (_settings.load())
    {
        refresh();
    }
}

void ProjectSettingsWindow::refresh()
{
    _names = bg2e::scene::Scene::projectScenes();
    _names.insert(_names.begin(), "Select a scene");
    const auto index = [&](const std::string& value) -> uint32_t
    {
        const auto it = std::find(_names.begin() + 1, _names.end(), value);
        return it == _names.end() ? 0 : static_cast<uint32_t>(it - _names.begin());
    };
    _editor = index(_settings.editor);
    _player = index(_settings.player);
}

void ProjectSettingsWindow::draw(AppDelegate& delegate)
{
    _window.draw([&]
    {
        drawContents(delegate);
    });
}

void ProjectSettingsWindow::drawContents(AppDelegate& delegate)
{
    using namespace bg2e::ui;
    if (!_settings.directory.empty())
    {
        Text::separator("Startup scenes");
        const bool editChanged = Value::comboBox("Editor scene", _names, _editor);
        const bool playChanged = Value::comboBox("Player scene", _names, _player);
        if (editChanged || playChanged)
        {
            _settings.editor = _editor ? _names[_editor] : "";
            _settings.player = _player ? _names[_player] : "";
            _status.clear();
            _settings.error.clear();
        }
        if (Button::button("Apply", false, !_editor || !_player))
        {
            _status = _settings.apply() ? "Startup scenes saved." : "";
        }
        if (Button::button("Refresh", true))
        {
            refresh();
            _validation = _name.empty() ? "" : _settings.nameError(_name);
            _status.clear();
            _settings.error.clear();
        }

        Text::separator("New scene");
        if (Value::text("Scene name", _name))
        {
            _validation = _settings.nameError(_name);
            _settings.error.clear();
            _status.clear();
        }
        const bool disabled = _name.empty() || !_validation.empty() || !delegate.canOpenDocument();
        if (Button::button("Add new scene", false, disabled) && _settings.createScene(_name))
        {
            const auto folder = _settings.directory / _name;
            _status = "Created " + _name + ".";
            _name.clear();
            refresh();
            delegate.openDocument(folder);
        }
        Text::text(_validation.empty() ? "Allowed characters are A-Z, a-z, 0-9 and _." : _validation);
    }
    else if (Button::button("Retry"))
    {
        open();
    }
    Text::text(_settings.error.empty() ? _status : _settings.error);
}

}
