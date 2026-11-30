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

#include <bg2e/scene/all.hpp>

#include <stdexcept>

namespace {

using namespace bg2e;
using namespace bg2e::scene;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Geometry builder component contract failed");
    }
}

template <typename Operation>
void rejects(Operation operation)
{
    try
    {
        operation();
    }
    catch (const std::invalid_argument&)
    {
        return;
    }
    require(false);
}

void checkAttachmentAndClone()
{
    auto node = std::make_shared<Node>("Builder");
    geobuild::Recipe recipe;
    const auto id = recipe.add({.label = "Box"}).value();
    geobuild::SavedSurfaceGroups groups;
    groups.lastGroupId = 1;
    groups.groups.push_back({1, "Stone"});
    auto builder = std::make_shared<GeometryBuilderComponent>(recipe, groups);
    auto output = std::make_shared<DrawableComponent>();
    node->setComponentsOrdered({std::make_shared<TransformComponent>(), output, builder});
    require(node->getComponent<GeometryBuilderComponent>() == builder.get());
    require(builder->outputOwner() == output.get());
    require(node->transform() != nullptr);
    node->transform()->setTranslation(3.0f, 2.0f, 1.0f);
    require(node->transform()->matrix()[3] == glm::vec4(3, 2, 1, 1));

    rejects([&] { node->addComponent(std::make_shared<GeometryBuilderComponent>()); });
    rejects([&] { node->addComponent(std::make_shared<DrawableComponent>()); });
    require(builder->outputOwner() == output.get());

    const auto clonedNode = node->clone();
    const auto* cloned = clonedNode->getComponent<GeometryBuilderComponent>();
    require(cloned && cloned != builder.get() && cloned->ownerNode() == clonedNode.get());
    require(cloned->outputOwner() && cloned->outputOwner() != output.get());
    require(cloned->recipe().find(id)->primitive.label == "Box");
    require(cloned->surfaceGroups().groups[0].label == "Stone");
    require(&cloned->surfaceGroups().groups[0] != &builder->surfaceGroups().groups[0]);

    auto imported = std::make_shared<Node>("Imported");
    auto importedOwner = std::make_shared<DrawableComponent>();
    importedOwner->setResourcePath("imported.bg2");
    imported->addComponent(importedOwner);
    rejects([&] { imported->addComponent(output); });
    auto unrelated = std::make_shared<GeometryBuilderComponent>();
    rejects([&] { imported->addComponent(unrelated); });
    rejects([&] { imported->setComponentsOrdered({importedOwner, unrelated}); });
    require(!unrelated->ownerNode() && imported->drawable() == importedOwner.get());
}

void checkBakedReference(bool ownerFirst)
{
    using namespace bg2e::json;
    const auto& registry = ComponentFactoryRegistry::get();
    require(registry.contains("GeometryBuilderComponent"));
    std::unique_ptr<Component> declaration(registry.createDefault("GeometryBuilderComponent"));
    require(dynamic_cast<GeometryBuilderComponent*>(declaration.get()));
    const auto builder = declaration->serializeReferences({});
    const auto drawable = JSON(JsonObject{{"type", JSON("Drawable")}, {"path", JSON("baked.bg2")}});
    const auto list = ownerFirst ? JsonList{drawable, builder} : JsonList{builder, drawable};
    Node loaded;
    loaded.deserialize(JSON(JsonObject{{"components", JSON(list)}}), {});
    const auto* restored = loaded.getComponent<GeometryBuilderComponent>();
    require(restored && restored->outputOwner() && restored->outputOwner() == loaded.drawable());
    require(!restored->outputOwner()->drawable());
    require(restored->outputOwner()->resourcePath().filename() == "baked.bg2");
}

}

int main()
{
    checkAttachmentAndClone();
    checkBakedReference(true);
    checkBakedReference(false);
}
