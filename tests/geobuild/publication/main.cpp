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

#include <bg2e/app/OffscreenApplication.hpp>
#include <bg2e/geobuild/SurfaceVertices.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/Node.hpp>

#include <array>
#include <stdexcept>

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;
using namespace bg2e::scene;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Geometry builder publication contract failed");
    }
}

auto bake(const Recipe& recipe)
{
    auto mesh = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe));
    return bakeSurfaceVertices(extractLogicalRegions(mesh), glm::mat4(1.0f));
}

void checkPublication(draw::Engine& engine)
{
    auto root = std::make_shared<Node>("Scene");
    auto node = std::make_shared<Node>("Builder");
    root->addChild(node);
    auto unrelated = std::make_shared<Node>("Unrelated");
    root->addChild(unrelated);
    auto unrelatedTransform = std::make_shared<TransformComponent>();
    unrelated->addComponent(unrelatedTransform);
    auto builder = std::make_shared<GeometryBuilderComponent>();
    node->addComponent(builder);

    const Recipe emptyRecipe;
    const auto empty = bake(emptyRecipe);
    const SurfaceGroups emptyGroups(empty.revision);
    require(builder->publish(emptyRecipe, empty, emptyGroups, engine).ok());
    require(!node->drawable());

    Recipe recipe;
    const auto operand = recipe.add({.label = "First geometry"}).value();
    const auto surface = bake(recipe);
    SurfaceGroups groups(surface.revision);
    require(builder->publish(recipe, surface, groups, engine).ok());
    auto* owner = node->drawable();
    require(owner && owner->drawable()->isLoaded());
    const auto handle = owner->resourceHandle();
    require(handle.valid());
    owner->drawable()->material().setRoughness(0.25f);

    auto instanceNode = std::make_shared<Node>("Instance");
    root->addChild(instanceNode);
    auto instance = std::make_shared<DrawableInstanceComponent>();
    instanceNode->addComponent(instance);
    require(instance->setResource(*handle.context(), handle).ok());
    auto instanceMaterial = instance->effectiveMaterial(0);
    instanceMaterial.setRoughness(0.75f);
    instance->setMaterial(instanceMaterial);
    instance->loadResources(engine);

    const auto checkSlots = [&](std::uint32_t count)
    {
        require(node->drawable() == owner && owner->resourceHandle() == handle);
        const auto model = owner->drawable();
        require(model->submeshesCount() == count && instance->submeshesCount() == count);
        require(instance->resourcesLoaded() && instanceNode->drawableInstance() == instance.get());
        require(model->materialDefinition(0).roughness() == 0.25f);
        require(model->material(0).roughness() == 0.25f);
        require(instance->effectiveMaterial(0).roughness() == 0.75f);
        require(instance->drawMaterial(0)->materialAttributes().roughness() == 0.75f);
        if (count > 1)
        {
            require(instance->effectiveMaterial(1).roughness() == model->materialDefinition(1).roughness());
            require(instance->drawMaterial(1)->materialAttributes().roughness() == model->material(1).roughness());
        }
    };

    // Grow the slot table, then move a face without changing its size.
    const auto first = groups.createGroup("First").value();
    const auto second = groups.createGroup("Second").value();
    require(groups.assign(*surface.revision, std::array<RegionId, 1>{0}, second));
    require(builder->publish(recipe, surface, groups, engine).ok());
    checkSlots(2);
    require(groups.assign(*surface.revision, std::array<RegionId, 1>{1}, first));
    require(builder->publish(recipe, surface, groups, engine).ok());
    checkSlots(3);
    require(owner->drawable()->submeshGroupName(1) == "First");
    require(owner->drawable()->submeshGroupName(2) == "Second");
    require(groups.assign(*surface.revision, std::array<RegionId, 1>{2}, first));
    require(builder->publish(recipe, surface, groups, engine).ok());
    checkSlots(3);

    auto before = owner->drawable();
    const auto beforeRevision = handle.geometryRevision();
    instance->reportRenderFailure();
    auto changed = recipe;
    require(changed.replace(operand, {.label = "Unpublished"}));
    const auto changedSurface = bake(changed);
    const SurfaceGroups changedGroups(changedSurface.revision);
    require(!builder->publish(changed, changedSurface, changedGroups, engine).ok());
    require(owner->drawable() == before && handle.geometryRevision() == beforeRevision);
    require(builder->recipe().find(operand)->primitive.label == "First geometry");
    require(instance->effectiveMaterial(0).roughness() == 0.75f);
    instance->retryResources();
    instance->loadResources(engine);

    require(groups.removeGroup(first) && groups.removeGroup(second));
    require(builder->publish(recipe, surface, groups, engine).ok());
    checkSlots(1);
    require(builder->publish(emptyRecipe, empty, emptyGroups, engine).code == draw::DrawableCacheCode::InUse);
    require(node->drawable() == owner && !builder->recipe().operands().empty());
    require(instance->clearResource().ok());
    instanceNode->removeComponent(instance);
    require(builder->publish(emptyRecipe, empty, emptyGroups, engine).ok());
    require(!node->drawable() && builder->recipe().operands().empty());

    Recipe disjoint = recipe;
    Primitive distant;
    distant.localTransform[3][0] = 8.0f;
    require(disjoint.add(distant, BooleanOperation::Intersect).has_value());
    const auto emptyBoolean = bake(disjoint);
    const SurfaceGroups disjointGroups(emptyBoolean.revision);
    require(builder->publish(disjoint, emptyBoolean, disjointGroups, engine).ok());
    require(!node->drawable() && builder->recipe().operands().size() == 2);
    require(unrelated->transform() == unrelatedTransform.get());
}

class Probe final : public app::DrawOffscreenApplicationDelegate {
  public:
    void initConfig(int, char**, app::DrawOffscreenApplicationConfig& config) override
    {
        config.extent = {8, 8};
        config.createDepthImage = false;
    }

    void init(draw::Engine* engine, gpu::OffscreenSurface*) override
    {
        checkPublication(*engine);
    }

    void render(const draw::FrameContext&) override
    {
    }

    bool continueRendering() const override
    {
        return false;
    }
};

}

int main(int argc, char** argv)
{
    bg2e::app::OffscreenApplication application;
    application.init(argc, argv, "bg2e.geobuild.publication", std::make_shared<Probe>());
    return application.run();
}
