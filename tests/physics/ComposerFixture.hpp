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

#include <SimulationSession.hpp>
#include <StageScene.hpp>
#include <command/component/ComponentCommands.hpp>
#include <workspaces/volume/VolumePublication.hpp>

#include <bg2e/db/scene.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/Scene.hpp>

#include <cmath>
#include <filesystem>
#include <stdexcept>

namespace physics_fixture {

using namespace bg2e;
using namespace bg2e::scene;
using namespace bg2e_composer;
using namespace bg2e_composer::workspaces::volume;
using Output = GeometryBuilderComponent::Destination;
using Collision = GeometryBuilderComponent::Collision;
namespace fs = std::filesystem;

inline void verify(bool ok, const char* message)
{
    if (!ok)
    {
        throw std::runtime_error(message);
    }
}

inline std::shared_ptr<Node> child(Node& parent, const std::string& name, glm::vec3 position)
{
    auto node = std::make_shared<Node>(name);
    node->addComponent(TransformComponent::makeTranslated(position));
    parent.addChild(node);
    return node;
}

inline std::shared_ptr<Node> named(Node& parent, const std::string& name)
{
    for (const auto& node : parent.children())
    {
        if (node->name() == name)
        {
            return node;
        }
    }
    throw std::runtime_error("Missing fixture node " + name);
}

inline void build(draw::Engine& engine, Node& root)
{
    auto camera = child(root, "Editor camera", {0, 0, 0});
    camera->addComponent(new CameraComponent());
    camera->camera()->setProjection(new math::PerspectiveProjection());
    auto orbit = std::make_shared<OrbitCameraComponent>();
    orbit->setCenter({0, 1, 0});
    orbit->setRotation({20, 15});
    orbit->setDistance(14);
    orbit->setWheelSpeed(0.4f);
    camera->addComponent(orbit);
    orbit->update(0);
    auto light = child(root, "Key light", {0, 6, 1});
    light->addComponent(new LightComponent());
    light->light()->light().setIntensity(90);

    auto a = child(root, "Workshop", {0, 0, 0});
    auto b = child(root, "Lower deck", {4, -1.5f, 0});
    a->addComponent(new PhysicsDomainComponent());
    b->addComponent(new PhysicsDomainComponent());
    a->transform()->rotate(glm::radians(15.0f), 0, 1, 0);
    b->transform()->rotate(glm::radians(-35.0f), 0, 1, 0);

    const auto volume = [&](Node& parent, const std::string& name, glm::vec3 position,
                            glm::vec3 size, Output output, Collision collision = Collision::TriangleMesh)
    {
        auto node = child(parent, name, position);
        node->addComponent(new GeometryBuilderComponent());
        Draft draft;
        draft.destination = output;
        draft.collision = collision;
        geobuild::Primitive box{.label = name};
        box.localTransform = glm::scale(glm::mat4(1), size);
        verify(draft.recipe.add(box).has_value(), "Cannot create fixture box");
        if (name == "Bench visual")
        {
            geobuild::Primitive notch{.label = "Recess"};
            notch.localTransform = glm::scale(glm::translate(glm::mat4(1), glm::vec3(0, 0, 0.4f)),
                glm::vec3(0.8f, 0.45f, 0.5f));
            verify(draft.recipe.add(notch, geobuild::BooleanOperation::Subtract).has_value(), "Missing recess");
        }
        verify(publishDraft(root, node, false, draft, engine, {}, [] {}), "Fixture publication failed");
        return node;
    };
    auto floor = volume(*a, "Scaled floor", {0, -0.1f, 0}, {1, 1, 1}, Output::Both);
    floor->transform()->setScale(12, 0.2f, 12);
    volume(*b, "Landing", {0, -0.1f, 0}, {22, 0.2f, 18}, Output::Both);
    auto bench = child(*a, "Split bench", {2.3f, 0.45f, -1});
    volume(*bench, "Bench visual", {0, 0, 0}, {2, 0.9f, 0.8f}, Output::Drawable);
    volume(*bench, "Bench collision", {0, 0, 0}, {2, 0.9f, 0.8f}, Output::Collider);

    auto table = child(*a, "Table", {-2, 1, -1});
    table->addComponent(new RigidBodyComponent());
    const auto piece = [&](const std::string& name, glm::vec3 center, glm::vec3 size)
    {
        auto node = volume(*table, name, center, size, Output::Drawable);
        auto collider = std::make_shared<ColliderComponent>();
        ColliderComponent::Settings settings;
        settings.size = size;
        collider->setSettings(settings);
        node->addComponent(collider);
    };
    piece("Top", {0, 0.95f, 0}, {2, 0.1f, 1});
    int index = 0;
    for (float x : {-0.85f, 0.85f})
    {
        for (float z : {-0.35f, 0.35f})
        {
            piece("Leg " + std::to_string(++index), {x, 0.45f, z}, {0.12f, 0.9f, 0.12f});
        }
    }
    auto elevator = volume(*a, "Elevator", {0, 0.1f, 2}, {3, 0.2f, 3}, Output::Both, Collision::ConvexHull);
    auto driver = std::make_shared<RigidBodyComponent>();
    driver->setSettings({.mode = RigidBodyComponent::Mode::Kinematic});
    elevator->addComponent(driver);
    auto visitor = child(*a, "Visitor", {0, 0.25f, 2});
    visitor->addComponent(new CharacterControllerComponent());
    visitor->addComponent(new FirstPersonControllerComponent());
    auto capsule = std::make_shared<ColliderComponent>();
    capsule->setSettings({.kind = ColliderComponent::Kind::Capsule, .radius = 0.3f,
        .height = 1.8f, .offset = {0, 0.9f, 0}});
    visitor->addComponent(capsule);
    auto eyes = child(*visitor, "Eyes", {0, 1.6f, 0});
    eyes->addComponent(new CameraComponent());
    eyes->camera()->setProjection(new math::PerspectiveProjection());
}

inline void simulate(const std::shared_ptr<Node>& stageRoot, StageScene& stage)
{
    std::shared_ptr<Node> preview;
    {
        SimulationSession session(stageRoot);
        preview = session.preview;
        verify(session.domainCount() == 2 && session.visitor(), "Incomplete preview");
        auto& a = session.domainNode(0);
        auto elevator = named(a, "Elevator");
        auto table = named(a, "Table");
        auto* visitor = session.visitor();
        auto& world = session.world(0);
        const auto shape = world.shape(session.body(*table));
        verify(std::get<physics::Compound>(shape->geometry()).size() == 5, "Table lost a piece");
        const auto ticks = [&](int count)
        {
            for (int tick = 0; tick < count; ++tick)
            {
                session.advance(world.stepSeconds());
            }
        };
        ticks(30);
        session.raisePlatform(*elevator);
        ticks(60);
        verify(std::abs(visitor->transform()->translation().y - 1.2f) < 0.08f, "Visitor did not ride elevator");
        visitor->getComponent<bg2e::scene::FirstPersonControllerComponent>()->applyInput({0, 0}, {15, -12}, true);
        ticks(25);
        verify(visitor->transform()->translation().y > 2.6f, "Visitor missed ascending jump");
        ticks(100);
        verify(visitor->parent() == &a && std::abs(visitor->transform()->translation().y - 2.2f) < 0.08f &&
            std::abs(table->transform()->translation().y) < 0.08f, "Landing or scaled floor contact failed");
        const auto position = table->worldPosition();
        const auto direction = table->forwardVector();
        session.transfer(*table, 1);
        verify(table->parent() == &session.domainNode(1) && glm::distance(position, table->worldPosition()) < 1e-4f &&
            glm::distance(direction, table->forwardVector()) < 1e-4f, "Table jumped during transfer");
        verify(session.world(1).state(session.body(*table)).active, "Table entered lower deck asleep");
        ticks(120);
        const auto height = table->worldPosition().y;
        if (!(std::abs(height + 1.5f) < 0.08f))
        {
            const auto state = session.world(1).state(session.body(*table));
            throw std::runtime_error("Table missed lower deck. Expected Y = -1.5 m, actual Y = " +
                std::to_string(height) + " m, vertical speed = " + std::to_string(state.linearVelocity.y) +
                " m/s, active = " + std::to_string(state.active));
        }
    }
    stage.discardCandidate(preview);
}

inline std::shared_ptr<command::Dispatcher> dispatcher(uint64_t generation)
{
    return std::make_shared<command::Dispatcher>(generation, true,
        [](auto, auto*, auto run, auto) { run(); }, [](const auto&) {}, [](auto) {});
}

inline void exerciseDocument(draw::Engine& engine, const std::shared_ptr<StageScene>& stage,
    const std::shared_ptr<Node>& stageRoot, bool dirty)
{
    auto commands = stage->document().commands;
    auto& history = commands->history();
    auto root = stage->document().root;
    auto workshop = named(*root, "Workshop");
    auto visitor = named(*workshop, "Visitor");
    auto* input = visitor->getComponent<FirstPersonControllerComponent>();
    verify(input && input->settings().speed == 3, "Visitor properties failed to reload");
    manipulation::SelectionManager selection(&engine);
    verify(selection.addNodeToSelection(visitor.get()), "Cannot select visitor");
    auto* camera = stage->camera();
    verify(camera && camera->ownerNode()->name() == "Editor camera", "Wrong editing camera");
    const auto cameraMatrix = camera->ownerNode()->worldMatrix();
    auto* projection = camera->projection();
    const auto cameraPose = named(*visitor, "Eyes")->transform()->matrix();
    const auto visitorPose = visitor->transform()->matrix();
    const auto tablePose = named(*workshop, "Table")->transform()->matrix();
    const auto elevatorPose = named(*workshop, "Elevator")->transform()->matrix();
    const auto saved = history.savedState();
    const auto path = stage->document().savePath;
    const auto edit = [&](float speed, bool commit)
    {
        ui::ReflectionEditIntent intent;
        intent.path.push_back({input->typeName(), "speed", {}, false});
        intent.proposed = speed;
        auto transaction = std::make_unique<command::component::EditProperty>(stage, input->shared_from_this(), intent);
        verify(commands->beginCpuInteraction(std::move(transaction)).accepted(), "Inspector begin failed");
        verify(history.updateTransaction(intent).accepted() && input->settings().speed == speed, "Inspector preview failed");
        if (commit)
        {
            intent.proposed = speed + 1;
            verify(history.updateTransaction(intent).accepted() && history.commitTransaction().accepted(),
                "Inspector commit failed");
        }
        else
        {
            verify(history.cancelTransaction().accepted(), "Inspector cancel failed");
        }
    };
    if (dirty)
    {
        edit(4, true);
    }
    const float expectedSpeed = dirty ? 5 : 3;
    edit(6, true);
    verify(history.undo().accepted() && input->settings().speed == expectedSpeed, "Cannot prepare visitor redo");
    const auto baseline = history.documentState();
    edit(8, false);
    auto floor = named(*workshop, "Scaled floor");
    auto* owner = floor->drawable();
    auto* collider = floor->getComponent<ColliderComponent>();
    verify(owner && collider && collider->bakedSurface(), "Dual volume missing after load");
    const auto mesh = owner->resourceHandle();
    const auto surface = collider->bakedSurface();
    auto bench = named(*workshop, "Split bench");
    auto visual = named(*bench, "Bench visual");
    auto physical = named(*bench, "Bench collision");
    verify(visual->drawable() && !visual->getComponent<ColliderComponent>() && !physical->drawable() &&
        physical->getComponent<ColliderComponent>(), "Sibling outputs merged on reload");
    auto* proxy = physical->getComponent<ColliderComponent>();
    const auto proxySurface = proxy->bakedSurface();
    auto* builder = physical->getComponent<GeometryBuilderComponent>();
    verify(builder && proxySurface && builder->colliderOutput() == proxy, "Missing generated bench collider");
    Draft failed;
    failed.recipe = builder->recipe();
    failed.destination = Output::Collider;
    failed.collision = Collision::ConvexHull;
    bool recoveryFault = false;
    bool saveAttempted = false;
    const auto published = publishDraft(*root, physical, false, failed, engine, [&]
    {
        saveAttempted = true;
        return false;
    }, [&] { recoveryFault = true; }, {}, commands.get());
    verify(!published && saveAttempted && !recoveryFault && builder->colliderOutput() == proxy &&
        proxy->bakedSurface() == proxySurface && builder->collision() == Collision::TriangleMesh,
        "Failed volume save lost collision state");
    const auto checkDocument = [&]
    {
        stage->synchronizeDirty();
        verify(stage->document().root == root && stage->document().savePath == path &&
            stage->document().dirty == dirty && history.documentState() == baseline &&
            history.savedState() == saved && history.redoCount() == 1 && history.undoCount() == (dirty ? 1u : 0u),
            "Simulation changed document identity or replay history");
        verify(selection.selectedNode() == visitor.get() && stage->camera() == camera &&
            camera->projection() == projection && camera->ownerNode()->worldMatrix() == cameraMatrix &&
            visitor->getComponent<FirstPersonControllerComponent>() == input && input->settings().speed == expectedSpeed &&
            visitor->transform()->matrix() == visitorPose && named(*visitor, "Eyes")->transform()->matrix() == cameraPose &&
            named(*workshop, "Table")->transform()->matrix() == tablePose &&
            named(*workshop, "Elevator")->transform()->matrix() == elevatorPose,
            "Simulation changed authored selection, camera, settings or transforms");
        verify(builder->colliderOutput() == proxy && proxy->bakedSurface() == proxySurface &&
            floor->drawable() == owner && owner->resourceHandle() == mesh &&
            floor->getComponent<ColliderComponent>() == collider && collider->bakedSurface() == surface,
            "Simulation replaced a volume resource");
    };
    checkDocument();
    // Model an invalid authored placement for a failed entry. Restore the
    // exact matrix before comparing the rest of the live document.
    const auto frame = workshop->transform()->matrix();
    workshop->transform()->setScale(2);
    bool rejected = false;
    try
    {
        SimulationSession invalid(stageRoot);
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    workshop->transform()->setMatrix(frame);
    verify(rejected, "Simulation accepted a scaled domain");
    checkDocument();
    for (int pass = 0; pass < 2; ++pass)
    {
        verify(commands->settleWorkspaceHistory(command::WorkspaceHistory::Preserve).accepted(), "Workspace busy");
        simulate(stageRoot, *stage);
        checkDocument();
    }
    verify(history.redo().accepted() && input->settings().speed == 7 && history.undo().accepted(),
        "Visitor speed replay failed");
    checkDocument();
    selection.deselect();
}

// Keep the ordinary CTest run disposable. The explicit export mode accepts only
// a fresh directory, so rerunning the probe cannot replace someone's edits.
inline void run(draw::Engine& engine, const fs::path& directory)
{
    verify(fs::create_directories(directory), "Choose a new physics fixture directory");
    // File > Open selects a folder. Composer resolves Name/Name.json.
    const auto folder = fs::canonical(directory);
    const auto file = folder / (folder.filename().string() + ".json");
    auto stage = std::make_shared<StageScene>(&engine);
    auto root = std::make_shared<Node>("Physics workshop");
    try
    {
        auto stageRoot = stage->create(dispatcher(1));
        root->setDrawableCacheContext(engine.createDrawableCache());
        root->addComponent(new TransformComponent());
        build(engine, *root);
        db::SceneSaveReport report;
        if (!db::saveScene(root.get(), engine, file, nullptr, report) || !report.warnings.empty())
        {
            throw std::runtime_error("Physics fixture save failed: " + report.error +
                (report.warnings.empty() ? "" : report.warnings.front()));
        }
        stage->discardCandidate(root);
        root.reset();
        for (const bool dirty : {true, false})
        {
            auto candidate = stage->load(folder);
            stage->prepareTools(candidate);
            auto previous = stage->document().commands;
            const auto generation = stage->document().generation + 1;
            stage->adopt(candidate, folder, dispatcher(generation));
            verify(previous->shutdown().accepted(), "Could not retire replaced document");
            previous->releaseRetired();
            stage->releaseRetired();
            verify(stage->document().generation == generation && stage->document().savePath == fs::absolute(file) &&
                !stage->document().dirty && !stage->document().commands->history().redoCount(),
                "Replacement retained old history or lost the save path");
            exerciseDocument(engine, stage, stageRoot, dirty);
        }
        verify(stage->document().commands->shutdown().accepted(), "Cannot close fixture");
        stage->document().commands->releaseRetired();
    }
    catch (...)
    {
        stage->discardCandidate(root);
        stage->cleanup();
        throw;
    }
    stage->cleanup();
}

}
