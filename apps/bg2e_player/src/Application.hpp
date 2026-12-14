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

#pragma once

#include <bg2e/app/Application.hpp>

#include <memory>

namespace bg2e::draw {
class RenderSettingsPreferences;
}

namespace bg2e_player {

class Application final : public bg2e::app::Application {
public:
    void init(int argc, char** argv) override;

private:
    std::shared_ptr<bg2e::draw::RenderSettingsPreferences> _graphicsPreferences;
};

}
