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

#include "DraftHistory.hpp"

#include <functional>

namespace bg2e_composer::command { class Dispatcher; }
namespace bg2e::draw { class Engine; }
namespace bg2e::scene { class Node; }

namespace bg2e_composer::workspaces::volume {

// Translate every operand by the center offset of the evaluated local result.
bool centerRecipe(bg2e::geobuild::Recipe& recipe, const bg2e::geobuild::EvaluatedGeometry& geometry);

bool sameGeometry(const bg2e::geobuild::Recipe& a, const bg2e::geobuild::Recipe& b);

// Runs at a stopped graphics boundary. A failed save restores the published output.
bool publishDraft(bg2e::scene::Node& root, const std::shared_ptr<bg2e::scene::Node>& target,
    bool newNode, const Draft& draft, bg2e::draw::Engine& engine, const std::function<bool()>& save,
    const std::function<void()>& reportRecoveryFailure,
    std::shared_ptr<const bg2e::geobuild::LogicalRegions> confirmed = {},
    command::Dispatcher* dispatcher = nullptr);

}
