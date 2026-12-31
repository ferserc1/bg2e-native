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

#include <bg2e/db/scene.hpp>
#include <bg2e/db/detail/EditableScene.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <bg2e/draw/Drawable.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/geo/cube.hpp>
#include <bg2e/scene/DrawableComponent.hpp>

#include <algorithm>
#include <stdexcept>

namespace bg2e::draw::tests {
// Call manually at a stopped Engine boundary, using an existing disposable directory.
inline void runComposerCloneProbe(Engine& engine, const std::filesystem::path& directory)
{
    auto require = [](bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    };
    auto drawable = std::make_shared<Drawable>();
    drawable->setMesh(geo::createCube(1, 1, 1));
    drawable->load(&engine);
    auto original = std::make_shared<scene::Node>("Original");
    original->addComponent(new scene::DrawableComponent(drawable));
    auto copy = original->clone();
    copy->setName("Independent copy");
    auto cloned = copy->drawable()->drawable();
    require(cloned != drawable && cloned->mesh() != drawable->mesh() && cloned->drawMesh() != drawable->drawMesh(),
        "Cloned CPU/GPU geometry is shared");
    require(cloned->drawMaterial(0) != drawable->drawMaterial(0), "Cloned material is shared");
    auto originalTexture = drawable->drawMaterial(0)->texture(TextureSlot::Albedo);
    auto copyTexture = cloned->drawMaterial(0)->texture(TextureSlot::Albedo);
    require(originalTexture != copyTexture && originalTexture->image() != copyTexture->image(), "Cloned GPU image is shared");
    const auto oldPosition = drawable->mesh()->vertices.at(0).position;
    cloned->mesh()->vertices.at(0).position.x += 2;
    cloned->reload();
    cloned->materialDefinition().setRoughness(0.23f);
    drawable->materialDefinition().setRoughness(0.81f);
    cloned->material().setRoughness(0.23f);
    drawable->material().setRoughness(0.81f);
    require(drawable->mesh()->vertices.at(0).position == oldPosition, "CPU clone edit changed original geometry");
    auto root = std::make_shared<scene::Node>("Clone export");
    original->setVisible(false);
    root->addChild(original);
    root->addChild(copy);
    const auto path = directory / "composer-independent-clones.json";
    db::SceneSaveReport report;
    require(db::detail::saveEditableScene(root.get(), engine, path, report), "Editable scene export failed");
    const auto saved = db::readSceneDocument(path);
    const auto& children = saved->objectValue().at("scene")->listValue().front()->objectValue().at("children")->listValue();
    require(children.front()->objectValue().contains("visible") && !children.back()->objectValue().contains("visible"),
        "Only hidden nodes should write editor visibility");
    const auto previous = saved->serialize();
    class InvalidRecord final : public scene::TransformComponent {
      public:
        std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path&) override
        {
            return json::JSON(json::JsonObject{{"type", json::JSON("WrongType")}});
        }
    };
    auto invalid = std::make_shared<scene::Node>("Broken child");
    invalid->addComponent(new InvalidRecord());
    root->addChild(invalid);
    require(!db::detail::saveEditableScene(root.get(), engine, path, report) &&
        report.error.find("Broken child/Transform") != std::string::npos &&
        db::readSceneDocument(path)->serialize() == previous, "Invalid record replaced the saved scene");
    auto loaded = db::loadScene(path, engine);
    const auto branch = loaded->rootNode()->children().at(0);
    const auto hidden = branch->children().at(0);
    const auto shown = branch->children().at(1);
    require(!loaded->isEditing() && !hidden->visible() && hidden->effectivelyVisible() && shown->visible(),
        "Loaded editor visibility affected the runtime scene or lost its saved value");
    loaded->setEditing(true);
    require(!hidden->effectivelyVisible() && shown->effectivelyVisible(), "Editor visibility did not round-trip");
    auto first = loaded->rootNode()->children().at(0)->children().at(0)->drawable()->drawable();
    auto second = loaded->rootNode()->children().at(0)->children().at(1)->drawable()->drawable();
    const auto maxX = [](const Drawable& model)
    {
        const auto& vertices = model.mesh()->vertices;
        return std::max_element(vertices.begin(), vertices.end(), [](const auto& a, const auto& b)
        {
            return a.position.x < b.position.x;
        })->position.x;
    };
    require(maxX(*second) > maxX(*first), "Export merged independent cloned geometry");
    require(first->material().roughness() != second->material().roughness(),
        "Export merged independent cloned materials");
    require(original->drawable()->resourcePath() != copy->drawable()->resourcePath(),
        "Complete export assigned a shared source reference to independent clones");
    first->cleanup();
    second->cleanup();
    cloned->cleanup();
    drawable->cleanup();
}
}
