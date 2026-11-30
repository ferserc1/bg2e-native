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

#include <workspaces/volume/DraftHistory.hpp>

#include <stdexcept>

namespace {

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Volume draft history contract failed");
    }
}

}

int main()
{
    using namespace bg2e_composer::workspaces::volume;
    Draft baseline;
    baseline.activeOperand = baseline.recipe.add({.label = "Cube"});
    DraftHistory history(baseline);
    require(history.current().recipe.operands().size() == 1);
    require(!history.step(false) && !history.step(true));
    require(!history.current().recipe.operands().front().operation);

    auto draft = history.current();
    draft.activeOperand = draft.recipe.add({.label = "Cutter"}, bg2e::geobuild::BooleanOperation::Subtract);
    draft.groups.groups.push_back({1, "Brick"});
    draft.groups.lastGroupId = 1;
    history.record(draft);
    require(history.step(false) && history.current().activeOperand == baseline.activeOperand);
    require(history.current().groups.groups.empty());
    require(history.step(true) && history.current().activeOperand == draft.activeOperand);
    require(history.current().groups.groups.front().label == "Brick");
    require(history.step(false));
    auto branch = history.current();
    branch.activeOperand = branch.recipe.add({.label = "Branch"});
    history.record(std::move(branch));
    require(!history.available(true));
    require(history.current().recipe.operands().back().primitive.label == "Branch");
    require(baseline.recipe.operands().size() == 1 && baseline.groups.groups.empty());

    const auto branchId = *history.current().activeOperand;
    history.select(baseline.activeOperand);
    require(history.current().activeOperand == baseline.activeOperand);
    auto reordered = history.current();
    require(reordered.recipe.move(branchId, 0));
    require(!reordered.recipe.operands().front().operation);
    history.record(std::move(reordered));
    auto removed = history.current();
    require(removed.recipe.remove(branchId));
    history.record(std::move(removed));
    require(history.current().recipe.operands().size() == 1);
    require(history.step(false) && history.current().recipe.operands().front().id == branchId);
    require(history.step(false) && history.current().recipe.operands().back().id == branchId);
    require(history.current().activeOperand == baseline.activeOperand);
}
