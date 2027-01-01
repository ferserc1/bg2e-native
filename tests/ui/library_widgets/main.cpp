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

#include <bg2e/ui/LabelGenerator.hpp>
#include <bg2e/ui/LibraryWidgets.hpp>

#include <iostream>
#include <stdexcept>

namespace {
using namespace bg2e;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

void testWidgetLabels()
{
    ui::LabelGenerator label("ui_1");
    ui::LabelGenerator other("ui_2");
    const auto first = label("Power");
    require(first == "Power##ui_1-ctrl_1" && label("Power") == "Power##ui_1-ctrl_2",
        "Repeated captions need independent IDs");
    require(other("Power") == "Power##ui_2-ctrl_1", "Panel prefixes or counters leaked across generators");
    require(label("", "speed") == "###ui_1-key_speed" && label("Speed", "speed") == "Speed###ui_1-key_speed",
        "A keyed widget must keep its ID when its caption changes");
    require(label() == "##ui_1-ctrl_3", "Keyed calls shifted the automatic sequence");
    label.reset();
    require(label("Power") == first && other("") == "##ui_2-ctrl_2",
        "Reset must replay only the selected panel's sequence");
}

void testNavigationAndSelection()
{
    auto library = std::make_shared<lib::Library>();
    auto group = std::make_unique<lib::GroupNode>();
    group->setName("Hidden group");
    group->setHidden(true);
    auto* nested = group.get();
    auto& hiddenModel = group->children().append(std::make_unique<lib::ModelNode>());
    hiddenModel.setId("chair");
    hiddenModel.setUuid("duplicate");
    hiddenModel.setHidden(true);
    library->root().append(std::move(group));
    auto& model = library->root().append(std::make_unique<lib::ModelNode>());
    auto& material = library->root().append(std::make_unique<lib::MaterialNode>());
    model.setId("chair");
    model.setUuid("duplicate");
    material.setId("chair");
    material.setUuid("duplicate");

    require(library->idPath(hiddenModel).empty(), "Missing ancestor ID yielded a partial path");
    nested->setId("parts");
    require(library->idPath(hiddenModel) == "parts/chair" && library->idPath(*nested) == "parts",
        "Hidden entry lost its full ID path");
    require(library->idPath(model).empty() && library->idPath(material).empty(),
        "Ambiguous entry was copyable");
    require(lib::Library{}.idPath(hiddenModel).empty(), "Foreign entry acquired a path");
    nested->setId("invalid/group");
    require(library->idPath(hiddenModel).empty(), "Slash in a group ID became a path separator");
    nested->setId("");

    ui::LibraryBrowser browser;
    browser.setLibrary(library);
    require(browser.visibleNodes() == std::vector<const lib::Node*>{&model, &material},
        "Normal listing did not filter the hidden group");
    require(browser.select(model) && browser.select(material, true) && browser.selection().size() == 2,
        "Sibling selection treated duplicate identifiers as the same node");
    require(!browser.select(hiddenModel, true), "Normal listing selected a node in a different group");
    browser.setSearch("CHAIR");
    require(browser.visibleNodes() == std::vector<const lib::Node*>{&hiddenModel, &model, &material},
        "Global search did not return hidden descendants");
    require(browser.select(model) && browser.select(hiddenModel, true) &&
        browser.selection() == std::vector<const lib::Node*>{&hiddenModel}, "Search allowed cross-group selection");
    require(browser.setCurrentGroup(nested) && browser.currentGroup() == nested &&
        browser.selection().empty() && browser.visibleNodes().empty(), "Group navigation retained unrelated state");
    browser.setShowHidden(true);
    require(browser.visibleNodes() == std::vector<const lib::Node*>{&hiddenModel}, "Hidden rows could not be shown");
    require(browser.select(hiddenModel), "Could not select the visible model");
    nested->children().remove(0);
    require(browser.selection().empty(), "Removed entries remained selected");
    auto removed = library->root().remove(0);
    require(!browser.currentGroup(), "Removed group remained current");
    browser.setLibrary(std::make_shared<lib::Library>());
    require(!browser.setCurrentGroup(nested) && browser.visibleNodes().empty(), "Rebinding retained another catalog's group");
}

void testMaterialInitialization()
{
    ui::LibraryMaterialEditor editor;
    base::MaterialAttributes attributes;
    require(editor.newMaterialModifier().apply(attributes), "Default material did not produce a valid modifier");
    editor.onGetMaterial([]
    {
        base::MaterialAttributes source;
        source.setRoughness(0.0f);
        source.setDoubleSided(true);
        source.setIndirectTextureMode(base::MaterialAttributes::IndirectTextureMode::BakedGlobalIllumination);
        source.setAoUVSet(1);
        return std::optional(source);
    });
    require(editor.newMaterialModifier().apply(attributes) && attributes.roughness() == 0.0f &&
        attributes.doubleSided() && attributes.aoUVSet() == 0, "New material did not use capture policy");
}

}

int main()
{
    try
    {
        testWidgetLabels();
        testNavigationAndSelection();
        testMaterialInitialization();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
