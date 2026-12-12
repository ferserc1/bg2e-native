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

#include "../../physics/ComposerFixture.hpp"
#include <workspaces/volume/VolumePublication.hpp>
#include <command/Dispatcher.hpp>
#include <bg2e/scene/ColliderComponent.hpp>

#include <bg2e/app/OffscreenApplication.hpp>
#include <bg2e/db/scene.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/Scene.hpp>

#include <array>
#include <fstream>
#include <iostream>
#include <limits>
#include <source_location>
#include <stdexcept>
#include <string_view>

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

std::shared_ptr<Node> findBuilder(Node& node, std::string_view name = {})
{
    if ((name.empty() || node.name() == name) && node.getComponent<GeometryBuilderComponent>())
    {
        return node.shared_from_this();
    }
    for (const auto& child : node.children())
    {
        if (auto found = findBuilder(*child, name))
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

    auto manual = std::make_shared<ColliderComponent>();
    target->addComponent(manual);
    auto conflicting = confirmed;
    conflicting.destination = GeometryBuilderComponent::Destination::Both;
    const auto priorRevision = handle.geometryRevision();
    rejected = false;
    try
    {
        publishDraft(root, target, false, conflicting, engine, {}, onFault);
    }
    catch (const std::runtime_error& error)
    {
        rejected = std::string_view(error.what()).find("Remove the existing Collider") != std::string_view::npos;
    }
    require(rejected && target->getComponent<ColliderComponent>() == manual.get() &&
        builder->destination() == GeometryBuilderComponent::Destination::Drawable &&
        builder->outputOwner() == owner && handle.geometryRevision() == priorRevision);
    target->removeComponent(manual);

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

    using Destination = GeometryBuilderComponent::Destination;
    using Collision = GeometryBuilderComponent::Collision;
    bg2e_composer::command::Dispatcher ledger(1, true, {}, {}, {});
    auto* generated = newNode->getComponent<GeometryBuilderComponent>();
    Draft both = cube;
    both.destination = Destination::Both;
    both.collision = Collision::ConvexHull;
    const auto dualPath = scratch / "dual" / "dual.json";
    require(publishDraft(root, newNode, false, both, engine, [&]
    {
        db::SceneSaveReport report;
        return db::saveScene(&root, engine, dualPath, nullptr, report) && report.warnings.empty();
    }, onFault, {}, &ledger));
    const auto savedState = ledger.history().documentState();
    require(!ledger.history().dirty());
    const auto dualScene = db::loadScene(dualPath);
    require(dualScene && dualScene->rootNode());
    // Deserialization wraps the saved root. The fixture also contains another builder.
    const auto reopenedVolume = findBuilder(*dualScene->rootNode(), newNode->name());
    require(reopenedVolume != nullptr);
    const auto* dual = reopenedVolume->getComponent<GeometryBuilderComponent>();
    require(dual->destination() == Destination::Both);
    require(dual->collision() == Collision::ConvexHull);
    require(dual->outputOwner() != nullptr);
    require(dual->colliderOutput() && dual->colliderOutput()->bakedSurface());
    auto* visual = generated->outputOwner();
    auto* physical = generated->colliderOutput();
    require(visual && physical && physical->bakedSurface());
    const auto savedResource = visual->resourcePath();
    const auto resource = visual->resourceHandle();
    const auto baked = physical->bakedSurface();
    require(dual->colliderOutput()->bakedSurface()->vertices == baked->vertices);
    require(dual->colliderOutput()->bakedSurface()->triangles == baked->triangles);
    const auto revision = resource.geometryRevision();
    Draft only = both;
    only.destination = Destination::Collider;
    auto reference = std::make_shared<DrawableInstanceComponent>();
    auto consumer = std::make_shared<Node>("Protected consumer");
    consumer->addComponent(reference);
    root.addChild(consumer);
    require(reference->setResource(*resource.context(), resource).ok());
    reference->loadResources(engine);
    rejected = false;
    try
    {
        publishDraft(root, newNode, false, only, engine, {}, onFault, {}, &ledger);
    }
    catch (const std::runtime_error&)
    {
        rejected = true;
    }
    require(rejected && generated->outputOwner() == visual && generated->colliderOutput() == physical &&
        generated->destination() == Destination::Both && resource.geometryRevision() == revision);
    require(reference->clearResource().ok());
    root.removeChild(consumer);
    require(!publishDraft(root, newNode, false, only, engine, [] { return false; }, onFault, {}, &ledger));
    require(ledger.history().documentState() == savedState && !ledger.history().dirty() &&
        generated->outputOwner() == visual && generated->colliderOutput() == physical);
    require(publishDraft(root, newNode, false, only, engine, {}, onFault, {}, &ledger));
    require(ledger.history().dirty());
    require(!newNode->drawable() && generated->colliderOutput()->bakedSurface() == baked);
    require(ledger.history().undo().accepted() && generated->outputOwner() == visual &&
        generated->outputOwner()->resourceHandle() == resource && generated->colliderOutput() == physical);
    require(visual->resourcePath() == savedResource && !ledger.history().dirty());
    require(ledger.history().undo().accepted() && !newNode->drawable() && !newNode->getComponent<ColliderComponent>());
    require(ledger.history().redo().accepted() && generated->outputOwner() == visual &&
        generated->colliderOutput()->bakedSurface() == baked);
    require(ledger.history().redo().accepted() && !newNode->drawable() &&
        generated->destination() == Destination::Collider && !recoveryFault);

    const auto inserted = std::make_shared<Node>("Collision sibling");
    inserted->addComponent(std::make_shared<GeometryBuilderComponent>());
    require(publishDraft(root, inserted, true, only, engine, {}, onFault, {}, &ledger));
    const auto* sibling = inserted->getComponent<ColliderComponent>();
    require(sibling && !inserted->drawable() && ledger.history().undo().accepted() && !inserted->parent());
    require(ledger.history().redo().accepted() && inserted->parent() == &root &&
        inserted->getComponent<ColliderComponent>() == sibling);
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
        if (_source == "--physics-fixture")
        {
            physics_fixture::run(*engine, _scratch);
            return;
        }
        checkPublication(*engine, _source, _scratch);
        physics_fixture::run(*engine, _scratch / "physics");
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
    try
    {
        require(argc == 3);
        bg2e::app::OffscreenApplication application;
        application.init(0, nullptr, "bg2e.geobuild.volume-publication",
            std::make_shared<Probe>(argv[1], fs::absolute(argv[2]).lexically_normal()));
        return application.run();
    }
    catch (const std::exception& error)
    {
        std::cerr << "Volume publication probe failed: " << error.what() << '\n';
        return 1;
    }
}
