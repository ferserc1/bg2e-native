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

#include <bg2e/app/OffscreenApplication.hpp>
#include <bg2e/db/scene.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/Scene.hpp>

#include <array>
#include <fstream>
#include <limits>
#include <source_location>
#include <stdexcept>

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;
using namespace bg2e::scene;
using namespace bg2e_composer::workspaces::volume;
namespace fs = std::filesystem;

void require(bool condition, std::source_location where = std::source_location::current())
{
    if (!condition)
    {
        throw std::runtime_error("Volume publication check failed at line " + std::to_string(where.line()));
    }
}

std::shared_ptr<Node> findBuilder(Node& node)
{
    if (node.getComponent<GeometryBuilderComponent>())
    {
        return node.shared_from_this();
    }
    for (const auto& child : node.children())
    {
        if (auto found = findBuilder(*child))
        {
            return found;
        }
    }
    return {};
}

void checkPublication(draw::Engine& engine, const fs::path& source, const fs::path& scratch)
{
    const auto scene = db::loadScene(source, engine);
    require(static_cast<bool>(scene));
    auto& root = *scene->rootNode();
    const auto target = findBuilder(root);
    require(static_cast<bool>(target));
    auto* builder = target->getComponent<GeometryBuilderComponent>();
    auto* owner = target->drawable();
    require(owner && owner->resourcesLoaded());
    const auto handle = owner->resourceHandle();
    const auto oldDrawable = owner->drawable();
    const auto oldOwnerPath = owner->resourcePath();
    const auto oldDefinition = builder->serializeReferences({})->serialize();
    const auto beforeMaterials = oldDrawable->submeshesCount();
    require(beforeMaterials >= 3);

    const auto instanceNode = std::make_shared<Node>("Rollback instance");
    const auto instance = std::make_shared<DrawableInstanceComponent>();
    instanceNode->addComponent(instance);
    root.addChild(instanceNode);
    require(instance->setResource(*handle.context(), handle).ok());
    auto instanceOverride = instance->effectiveMaterial(beforeMaterials - 1);
    instanceOverride.setRoughness(0.125f);
    instance->setMaterial(instanceOverride, beforeMaterials - 1);
    instance->loadResources(engine);

    auto draft = Draft{builder->recipe(), {}};
    const auto evaluated = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(draft.recipe));
    const auto regions = extractLogicalRegions(evaluated);
    auto groups = SurfaceGroups::restore(regions, draft.recipe, builder->surfaceGroups());
    std::vector<RegionId> groupedFaces;
    for (RegionId id = 0; id < groups.assignments().size(); ++id)
    {
        if (groups.assignments()[id])
        {
            groupedFaces.push_back(id);
        }
    }
    const auto combined = groups.createGroup("Combined").value();
    require(groups.assign(*regions, groupedFaces, combined));
    draft.groups = groups.save(draft.recipe);
    DraftHistory history({builder->recipe(), builder->surfaceGroups()});
    history.record(draft);

    bool recoveryFault = false;
    const auto onFault = [&] { recoveryFault = true; };
    const auto impossible = scratch / "blocked";
    {
        std::ofstream blocker(impossible);
        blocker << "A regular file cannot be a scene directory.";
    }
    require(!publishDraft(root, target, false, draft, engine, [&]
    {
        require(owner->drawable()->submeshesCount() == 2);
        require(instance->submeshesCount() == 2);
        db::SceneSaveReport report;
        return db::saveScene(&root, engine, impossible / "scene.json", nullptr, report);
    }, onFault));
    require(!recoveryFault && owner->drawable() == oldDrawable && owner->resourceHandle() == handle);
    require(owner->resourcePath() == oldOwnerPath && builder->serializeReferences({})->serialize() == oldDefinition);
    require(instanceNode->drawableInstance() == instance.get() && instance->submeshesCount() == beforeMaterials);
    require(instance->effectiveMaterial(beforeMaterials - 1).roughness() == 0.125f);
    require(handle.context()->queryUsage(handle).sceneInstances == 1 && history.available(false));

    Draft bad = draft;
    auto impossibleCylinder = Primitive{.kind = PrimitiveKind::Cylinder};
    impossibleCylinder.tessellation.radialSegments = std::numeric_limits<std::uint32_t>::max();
    require(bad.recipe.add(impossibleCylinder, BooleanOperation::Subtract).has_value());
    bool rejected = false, saveCalled = false;
    try
    {
        publishDraft(root, target, false, bad, engine, [&] { saveCalled = true; return true; }, onFault);
    }
    catch (const std::runtime_error&)
    {
        rejected = true;
    }
    require(rejected && !saveCalled && owner->drawable() == oldDrawable && !recoveryFault);

    const auto savedPath = scratch / "saved" / "saved.json";
    require(publishDraft(root, target, false, draft, engine, [&]
    {
        db::SceneSaveReport report;
        return db::saveScene(&root, engine, savedPath, nullptr, report) && report.warnings.empty();
    }, onFault));
    require(fs::is_regular_file(savedPath) && owner->resourceHandle() == handle);
    const auto& previousVertices = oldDrawable->mesh()->vertices;
    const auto& vertices = owner->drawable()->mesh()->vertices;
    require(vertices.size() == previousVertices.size());
    for (std::size_t i = 0; i < vertices.size(); ++i)
    {
        require(vertices[i].texCoord0 == previousVertices[i].texCoord0 && vertices[i].texCoord1 == previousVertices[i].texCoord1);
    }
    const auto reopened = db::loadScene(savedPath);
    const auto reopenedBuilder = findBuilder(*reopened->rootNode());
    require(reopenedBuilder->getComponent<GeometryBuilderComponent>()->surfaceGroups().assignments.size() == groupedFaces.size());
    require(instance->submeshesCount() == 2 && handle.context()->queryUsage(handle).sceneInstances == 1);

    const auto cutter = builder->recipe().operands().back().id;
    const auto resizeCutter = [&](Draft& state, float width)
    {
        auto primitive = state.recipe.find(cutter)->primitive;
        primitive.localTransform[0][0] = width;
        require(state.recipe.replace(cutter, std::move(primitive)));
    };
    Draft confirmed{builder->recipe(), builder->surfaceGroups()};
    resizeCutter(confirmed, 0.9f);
    const auto confirmedPath = scratch / "confirmed" / "confirmed.json";
    require(publishDraft(root, target, false, confirmed, engine, [&]
    {
        db::SceneSaveReport report;
        return db::saveScene(&root, engine, confirmedPath, nullptr, report) && report.warnings.empty();
    }, onFault));
    const auto confirmedDrawable = owner->drawable();
    const auto confirmedRevision = handle.geometryRevision();
    confirmed.groups = builder->surfaceGroups();
    {
        DraftHistory later(confirmed);
        auto unconfirmed = later.current();
        resizeCutter(unconfirmed, 0.95f);
        later.record(std::move(unconfirmed));
        require(later.current().recipe.find(cutter)->primitive.localTransform[0][0] == 0.95f);
        // Cancel destroys the private draft without calling publishDraft.
    }
    require(builder->recipe().find(cutter)->primitive.localTransform[0][0] == 0.9f);
    require(owner->drawable() == confirmedDrawable && handle.geometryRevision() == confirmedRevision);
    const auto confirmedReload = db::loadScene(confirmedPath);
    const auto confirmedBuilder = findBuilder(*confirmedReload->rootNode())->getComponent<GeometryBuilderComponent>();
    require(confirmedBuilder->recipe().find(cutter)->primitive.localTransform[0][0] == 0.9f);

    const Draft empty;
    rejected = false;
    try
    {
        publishDraft(root, target, false, empty, engine, {}, onFault);
    }
    catch (const std::runtime_error&)
    {
        rejected = true;
    }
    require(rejected && target->drawable() == owner);
    require(instance->clearResource().ok());
    root.removeChild(instanceNode);
    require(!publishDraft(root, target, false, empty, engine, [] { return false; }, onFault));
    require(target->drawable() == owner && owner->resourceHandle() == handle);
    require(publishDraft(root, target, false, empty, engine, {}, onFault));
    require(!target->drawable() && builder->recipe().operands().empty());

    const auto newNode = std::make_shared<Node>("New volume");
    newNode->addComponent(std::make_shared<GeometryBuilderComponent>());
    Draft cube;
    require(cube.recipe.add({}).has_value());
    require(!publishDraft(root, newNode, true, cube, engine, [] { return false; }, onFault));
    require(!newNode->parent() && !newNode->drawable() &&
        newNode->getComponent<GeometryBuilderComponent>()->recipe().operands().empty());
    require(publishDraft(root, newNode, true, empty, engine, {}, onFault));
    require(newNode->parent() == &root && !newNode->drawable() && !recoveryFault);
}

class Probe final : public app::DrawOffscreenApplicationDelegate {
  public:
    Probe(fs::path source, fs::path scratch) : _source(std::move(source)), _scratch(std::move(scratch))
    {
    }

    void initConfig(int, char**, app::DrawOffscreenApplicationConfig& config) override
    {
        config.extent = {8, 8};
        config.createDepthImage = false;
    }

    void init(draw::Engine* engine, gpu::OffscreenSurface*) override
    {
        checkPublication(*engine, _source, _scratch);
    }

    void render(const draw::FrameContext&) override
    {
    }

    bool continueRendering() const override
    {
        return false;
    }

  private:
    fs::path _source, _scratch;
};

}

int main(int argc, char** argv)
{
    require(argc == 3);
    bg2e::app::OffscreenApplication application;
    application.init(0, nullptr, "bg2e.geobuild.volume-publication", std::make_shared<Probe>(argv[1], argv[2]));
    return application.run();
}
