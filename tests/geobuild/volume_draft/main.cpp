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

#include <workspaces/volume/VolumePublication.hpp>

#include <stdexcept>

namespace {

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Volume draft history contract failed");
    }
}

void checkCenterVolume()
{
    using namespace bg2e::geobuild;
    using namespace bg2e_composer::workspaces::volume;
    Draft draft;
    require(!centerRecipe(draft.recipe, EvaluatedGeometry{}));

    // The box spans X = [2, 6]. A cutter extending to X = 8 leaves [2, 4].
    Primitive box;
    box.localTransform[0][0] = 4;
    box.localTransform[3] = {4, -2, 5, 1};
    const auto seed = draft.recipe.add(box).value();
    Primitive cutter = box;
    cutter.localTransform[1][1] = 2;
    cutter.localTransform[2][2] = 2;
    cutter.localTransform[3].x = 6;
    draft.activeOperand = draft.recipe.add(cutter, BooleanOperation::Subtract).value();
    DraftHistory history(draft);

    const auto geometry = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(draft.recipe));
    require(centerRecipe(draft.recipe, *geometry));
    require(draft.recipe.find(seed)->primitive.localTransform[3] == glm::vec4(1, 0, 0, 1));
    const auto* cut = draft.recipe.find(*draft.activeOperand);
    require(cut->operation == BooleanOperation::Subtract);
    require(cut->primitive.localTransform[3] == glm::vec4(3, 0, 0, 1));
    require(cut->primitive.localTransform[1] == cutter.localTransform[1]);
    const auto centered = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(draft.recipe));
    require(!centered->indices.empty() && !centerRecipe(draft.recipe, *centered));
    history.record(draft);
    require(history.step(false) && history.current().recipe.find(seed)->primitive.localTransform == box.localTransform);
    require(history.step(true) && history.current().activeOperand == draft.activeOperand &&
        sameGeometry(history.current().recipe, draft.recipe));
}

}

int main()
{
    checkCenterVolume();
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
