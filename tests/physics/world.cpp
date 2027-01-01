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

#include <bg2e/scene/UIInteractionComponent.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/InputVisitor.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/physics/all.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/geobuild/SurfaceVertices.hpp>
#include <workspaces/volume/DraftHistory.hpp>
#include <bg2e/manipulation/GizmoAndSelectionRenderer.hpp>
#include "../../lib/src/bg2e/manipulation/ColliderOutline.hpp"
#include <bg2e/json/JsonParser.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/TriggerBaseComponent.hpp>
#include <bg2e/scene/TriggerComponent.hpp>
#include <bg2e/reflection/Registry.hpp>
#include <command/SceneRetention.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <Document.hpp>
#include <SimulationSession.hpp>
#include <DomainTransfer.hpp>
#include <command/scene/NodeCommands.hpp>
#include <command/scene/TransformInteraction.hpp>

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

namespace {
using namespace bg2e::physics;

void check(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

template<class Error = std::invalid_argument>
void rejects(auto operation)
{
    try
    {
        operation();
    }
    catch (const Error&)
    {
        return;
    }
    throw std::runtime_error("Expected physics operation to fail");
}

void fallingBody(const Runtime& runtime)
{
    World world(runtime);
    World other(runtime);
    other.setGravity(glm::vec3(0));
    BodySettings ball{runtime.createShape(Sphere{0.5f}), Motion::Dynamic};
    ball.pose.position.y = 3;
    auto falling = world.createBody(ball);
    auto floating = other.createBody(ball);
    check(!world.contains(floating) && !other.contains(falling), "Foreign handle accepted");
    rejects([&]
    {
        other.destroyBody(falling);
    });
    rejects([&]
    {
        world.state(floating);
    });

    BodySettings floor{runtime.createShape(Box{{12, 1, 12}})};
    floor.pose.position.y = -0.5;
    world.createBody(floor);
    world.step();
    check(world.state(falling).linearVelocity.y < 0, "Default gravity did not accelerate body");
    check(other.state(floating).pose.position.y == 3, "Stepping one world advanced another");
    for (int i = 0; i < 240; ++i)
    {
        world.step();
        other.step();
    }
    auto landed = world.state(falling);
    check(std::abs(landed.pose.position.y - 0.5) < 0.04 && std::abs(landed.linearVelocity.y) < 0.01,
        "Sphere did not settle on the floor");
    check(other.state(floating).pose.position.y == 3, "Gravity leaked between worlds");
    world.setAwake(falling, false);
    check(!world.state(falling).active, "Body did not sleep");
    world.applyImpulse(falling, {0, 100, 0});
    check(world.state(falling).active, "Impulse did not wake body");
}

void continuousCollision(const Runtime& runtime)
{
    World world(runtime);
    world.setGravity(glm::vec3(0));
    BodySettings wall{runtime.createShape(Box{{0.05f, 4, 4}})};
    world.createBody(wall);

    BodySettings projectile{runtime.createShape(Sphere{0.1f}), Motion::Dynamic};
    projectile.pose.position = {-0.5, 0, 0};
    projectile.linearVelocity = {100, 0, 0};
    projectile.linearDamping = 0;
    auto discrete = world.createBody(projectile);
    world.step();
    check(world.state(discrete).pose.position.x > 0.125, "Discrete projectile did not cross the test wall");
    world.destroyBody(discrete);

    projectile.motionQuality = MotionQuality::LinearCast;
    auto continuous = world.createBody(projectile);
    world.step();
    check(world.state(continuous).pose.position.x < 0, "LinearCast projectile tunneled through the wall");
}

void shapes(const Runtime& runtime)
{
    rejects([&]
    {
        runtime.createShape(Box{{0, 1, 1}});
    });
    rejects([&]
    {
        runtime.createShape(Capsule{1, 1});
    });
    rejects([&]
    {
        runtime.createShape(Sphere{std::numeric_limits<float>::quiet_NaN()});
    });
    rejects([&]
    {
        runtime.createShape(Cylinder{-1, 1});
    });
    rejects([&]
    {
        runtime.createShape(Compound{});
    });
    rejects([&]
    {
        runtime.createShape(TriangleMesh{{{0, 0, 0}}, {{0, 1, 2}}});
    });
    auto mesh = runtime.createShape(TriangleMesh{{{0, 0, 0}, {0, 0, 1}, {1, 0, 0}}, {{0, 1, 2}}});
    check(mesh->staticOnly(), "Mesh must be static");
    World world(runtime);
    rejects([&]
    {
        world.createBody({mesh, Motion::Dynamic});
    });
    world.createBody({mesh});
    auto hull = runtime.createShape(ConvexHull{{{0, 0, 0}, {0, 0, 1}, {1, 0, 0}, {0, 1, 0}}});
    auto assembly = runtime.createShape(Compound{
        {hull, Pose{{1, 0, 0}}}, {runtime.createShape(Cylinder{0.2f, 1}), Pose{{3, 0, 0}}}});
    check(std::get<Compound>(assembly->geometry()).front().shape == hull, "Lost compound geometry");
    BodySettings body{assembly, Motion::Kinematic};
    body.pose.position.y = 5;
    auto id = world.createBody(body);
    check(world.shape(id) == assembly, "Body lost its shared shape");
    check(std::abs(world.state(id).pose.position.x) < 1e-5, "Compound origin shifted");
    world.setKinematicTarget(id, Pose{{1, 5, 0}});
    world.step();
    check(std::abs(world.state(id).linearVelocity.x - 60) < 1e-3f, "Missing solved kinematic velocity");
    check(std::abs(world.state(id).pose.position.x - 1) < 1e-5, "Kinematic target missed");
    world.step();
    check(std::abs(world.state(id).pose.position.x - 1) < 1e-5 &&
        glm::length(world.state(id).linearVelocity) < 1e-5f, "Kinematic target overshot or failed to stop");
}

void lifetime(const Runtime& runtime)
{
    WorldSettings settings;
    settings.maxBodies = 1;
    World world(runtime, settings);
    BodySettings body{runtime.createShape(Box{{2, 1, 1}}), Motion::Dynamic};
    body.mass = Mass{0};
    rejects([&]
    {
        world.createBody(body);
    });
    body.mass = Mass{2};
    auto first = world.createBody(body);
    rejects<std::length_error>([&]
    {
        world.createBody(body);
    });
    world.applyImpulse(first, {4, 0, 0});
    check(std::abs(world.state(first).linearVelocity.x - 2) < 1e-5f, "Wrong explicit mass");
    world.destroyBody(first);
    body.mass = Density{2};
    auto second = world.createBody(body);
    rejects([&]
    {
        world.state(first);
    });
    world.applyImpulse(second, {4, 0, 0});
    check(std::abs(world.state(second).linearVelocity.x - 1) < 1e-5f, "Wrong density-derived mass");
    double x = runtime.usesDoublePositions() ? 16777216.125 : 1024.125;
    world.setPose(second, Pose{{x, 0, 0}});
    check(world.state(second).pose.position.x == x, "Position lost precision");
}

void domainSession(bool saved)
{
    using namespace bg2e::scene;
    using namespace bg2e_composer;
    using command::Dispatcher;
    auto root = std::make_shared<Node>("Root");
    root->addComponent(new TransformComponent());
    auto child = std::make_shared<Node>("Child");
    auto domain = std::make_shared<PhysicsDomainComponent>();
    check(bg2e::reflection::TypeRegistry::get().type(domain->typeName()) &&
        command::supportedComponent(*domain), "Missing domain inspector or history adapter");
    domain->setGravity({0, -3, 0});
    domain->setSuspensionDistance(100);
    rejects([&]
    {
        domain->setSuspensionDistance(-1);
    });
    child->addComponent(domain);
    root->addChild(child);
    Node restored;
    restored.deserialize(root->serializeReferences({}), {});
    auto* loaded = restored.children().at(0)->getComponent<PhysicsDomainComponent>();
    check(loaded && loaded->gravity() == domain->gravity() && loaded->suspensionDistance() == 100,
        "Domain serialization failed");

    auto outer = std::make_shared<PhysicsDomainComponent>();
    root->addComponent(outer);
    auto camera = std::make_shared<CameraComponent>();
    camera->setProjection(new bg2e::math::PerspectiveProjection());
    root->addComponent(camera);
    Scene scene;
    scene.setSceneRoot(root);
    scene.setMainCamera(camera.get());

    Document doc;
    doc.root = root;
    doc.generation = 7;
    doc.commands = std::make_shared<Dispatcher>(doc.generation, true,
        Dispatcher::Scheduler{}, Dispatcher::EffectHandler{}, Dispatcher::Completion{});
    auto& history = doc.commands->history();
    const bg2e::app::CommandContext context{.generation = doc.generation};
    using Rename = command::scene::RenameNode;
    check(history.execute(std::make_unique<Rename>(child, "Edited"), context).accepted(), "Edit failed");
    if (saved)
    {
        check(history.markSaved().accepted(), "Could not mark saved");
    }
    check(history.execute(std::make_unique<Rename>(child, "Redo"), context).accepted() &&
        history.undo().accepted(), "Could not prepare redo branch");
    doc.synchronizeDirty();
    const auto identity = history.documentState();
    const auto baseline = history.savedState();

    const auto previewFrame = [&](float scale)
    {
        auto interaction = std::make_unique<command::scene::TransformInteraction>(root,
            [&] { return doc.root == root && doc.generation == context.generation; }, [] {});
        check(doc.commands->beginCpuInteraction(std::move(interaction)).accepted(),
            "Could not start a domain transform");
        root->transform()->setScale(scale);
        check(history.updateTransaction({}).accepted() &&
            !doc.commands->settleWorkspaceHistory(command::WorkspaceHistory::Preserve).accepted(),
            "Simulation admitted a live preview");
    };
    previewFrame(2);
    check(history.cancelTransaction().accepted() && root->transform()->matrix() == glm::mat4(1) &&
        history.documentState() == identity && history.savedState() == baseline &&
        history.undoCount() == 1 && history.redoCount() == 1, "Preview cancellation lost the redo branch");

    for (int i = 0; i < 2; ++i)
    {
        check(doc.commands->settleWorkspaceHistory(command::WorkspaceHistory::Preserve).accepted(),
            "Could not settle workspace");
        SimulationSession session(root);
        check(session.authored == root && session.preview != root && session.domainCount() == 2,
            "Missing isolated domain preview");
        check(session.preview->scene()->mainCamera() != camera.get() &&
            session.preview->camera()->projection() != camera->projection(), "Shared active camera");
        check(session.world(0).gravity() == outer->gravity() && session.world(1).gravity() == domain->gravity(),
            "Incorrect local gravity");
        session.world(0).setGravity({1, 0, 0});
        auto previewChild = session.preview->children().at(0);
        previewChild->getComponent<PhysicsDomainComponent>()->setGravity({0, 0, 0});
        Runtime runtime;
        auto& local = session.world(1);
        auto ball = local.createBody({runtime.createShape(Sphere{0.25f}), Motion::Dynamic});
        auto transport = glm::translate(glm::mat4(1), glm::vec3(5, 0, 0));
        session.preview->transform()->setMatrix(glm::rotate(transport, 0.5f, glm::vec3(0, 0, 1)));
        session.advance(1.0f / 60);
        const auto motion = local.state(ball);
        check(motion.linearVelocity.y < 0 && motion.linearVelocity.x == 0 &&
            motion.pose.position.x == 0, "Transport changed domain-local dynamics");
        check(session.world(1).gravity() == domain->gravity() && domain->gravity().y == -3 &&
            root->transform()->matrix() == glm::mat4(1), "Preview changed authored state");
    }

    {
        SimulationSession session(root);
        session.preview->transform()->setMatrix(glm::mat4(0));
        rejects<std::runtime_error>([&]
        {
            session.advance(1.0f / 60);
        });
    }
    for (int i = 0; i < 3; ++i)
    {
        glm::mat4 invalid(1);
        if (i == 0)
        {
            invalid[0][0] = 2;
        }
        else if (i == 1)
        {
            invalid[1][0] = 0.3f;
        }
        else
        {
            invalid[2][2] = 0;
        }
        root->transform()->setMatrix(invalid);
        check(!validateNodeComponents(*child).empty(), "Missing ancestor frame diagnostic");
        rejects([&]
        {
            SimulationSession failed(root);
        });
    }
    root->transform()->setMatrix(glm::mat4(1));
    doc.synchronizeDirty();
    check(doc.root == root && doc.generation == 7 && scene.mainCamera() == camera.get() &&
        history.documentState() == identity && history.savedState() == baseline &&
        history.undoCount() == 1 && history.redoCount() == 1 && doc.dirty == !saved,
        "Simulation changed document or history identity");
    check(history.redo().accepted() && child->name() == "Redo", "Redo lost after simulation");
    previewFrame(1.5f);
    root->transform()->setScale(2);
    check(history.updateTransaction({}).accepted() && history.commitTransaction().accepted() &&
        history.undoCount() == 3, "Domain transform was not committed once");
    const auto invalidState = history.documentState();
    rejects([&]
    {
        SimulationSession failed(root);
    });
    check(history.documentState() == invalidState && history.savedState() == baseline &&
        history.undo().accepted() && root->transform()->matrix() == glm::mat4(1) &&
        history.redo().accepted() && root->transform()->matrix()[0].x == 2 &&
        history.undo().accepted(), "Rejected entry broke transform replay");
    SimulationSession recovered(root);
    check(recovered.domainCount() == 2, "Corrected domain could not start simulation");
}

using Node = bg2e::scene::Node;
using Collider = bg2e::scene::ColliderComponent;
using RigidBody = bg2e::scene::RigidBodyComponent;
using Domain = bg2e::scene::PhysicsDomainComponent;

std::shared_ptr<Node> childOf(Node& parent, const char* name, glm::vec3 position = glm::vec3(0))
{
    auto node = std::make_shared<Node>(name);
    node->addComponent(bg2e::scene::TransformComponent::makeTranslated(position));
    parent.addChild(node);
    return node;
}

struct Fixture {
    std::shared_ptr<Node> root = std::make_shared<Node>("Domain");
    bg2e::scene::Scene scene;

    Fixture()
    {
        root->addComponent(new Domain());
        root->addComponent(new bg2e::scene::CameraComponent());
        root->camera()->setProjection(new bg2e::math::PerspectiveProjection());
        scene.setSceneRoot(root);
        scene.setMainCamera(root->camera());
    }
};

void domainCoordinates()
{
    Fixture fixture;
    auto nested = childOf(*fixture.root, "Nested", {10, 0, 0});
    nested->addComponent(new Domain());
    auto emitter = childOf(*nested, "Emitter", {2, 3, 4});
    emitter->transform()->scale(2.0f);
    auto* component = emitter->transform();
    auto* domain = component->physicsDomain();
    check(domain && component->physicsDomainNode() == nested.get() &&
        domain == nested->physicsDomain(), "Nearest domain lookup failed");
    check(domain->relativePosition(emitter.get(), {1, 0, 0}) == glm::vec3(4, 3, 4) &&
        domain->relativeVector(emitter.get(), {1, 0, 0}) == glm::vec3(1, 0, 0),
        "Domain conversion confused points and physical vectors");
    Domain detached;
    check(!detached.physicsDomain() && !detached.spawn(emitter) && !detached.despawn(),
        "Detached component reported an owner");
    rejects([&]
    {
        detached.relativeMatrix(emitter.get());
    });
}

void ownershipAndPersistence()
{
    Fixture fixture;
    auto owner = childOf(*fixture.root, "Owner", {0, 3, 0});
    owner->transform()->setScale(2, 1, 1);
    auto body = std::make_shared<RigidBody>();
    RigidBody::Settings material;
    material.useDensity = true;
    material.density = 4;
    material.friction = 0.75f;
    material.linearDamping = 0;
    material.motionQuality = MotionQuality::LinearCast;
    body->setSettings(material);
    check(body->bodySettings().motionQuality == MotionQuality::LinearCast,
        "Rigid body did not propagate motion quality");
    owner->addComponent(body);
    owner->addComponent(new Collider());
    auto pivot = childOf(*owner, "Pivot", {1, 0, 0});
    auto leg = childOf(*pivot, "Leg", {0, -1, 0});
    auto part = std::make_shared<Collider>();
    Collider::Settings dimensions;
    dimensions.offset = {0.5f, 0, 0};
    dimensions.size = {0.5f, 2, 1};
    part->setSettings(dimensions);
    leg->addComponent(part);
    check(part->bodyOwner() == body.get() && part->domain() == fixture.root->getComponent<Domain>(),
        "Wrong owner across intermediate transforms");
    check(bg2e_composer::command::supportedComponent(*body) && bg2e_composer::command::supportedComponent(*part) &&
        bg2e::reflection::TypeRegistry::get().type(part->typeName()) &&
        bg2e::reflection::TypeRegistry::get().type(body->typeName()), "Physics authoring adapter missing");

    using namespace bg2e::json;
    auto oldData = body->serialize({});
    oldData->objectValue().erase("motionQuality");
    RigidBody oldBody;
    oldBody.deserialize(oldData, {});
    check(oldBody.settings().motionQuality == MotionQuality::Discrete,
        "Legacy rigid body did not default to discrete detection");
    auto data = JSON(JsonObject{{"scene", JSON(JsonList{fixture.root->serializeReferences({})})}});
    auto loaded = bg2e::scene::Scene::deserialize(JsonParser(data->serialize()).parse(), {});
    auto restored = loaded->rootNode()->children().at(0)->children().at(0);
    auto* savedBody = restored->getComponent<RigidBody>();
    auto* savedPart = restored->children().at(0)->children().at(0)->getComponent<Collider>();
    check(savedBody && savedBody->settings() == material && savedPart && savedPart->settings() == dimensions &&
        savedPart->bodyOwner() == savedBody, "Physics settings or ownership lost in round trip");
    auto clone = owner->clone();
    check(clone->getComponent<RigidBody>()->settings().motionQuality == MotionQuality::LinearCast,
        "Cloned rigid body lost motion quality");
    check(clone->getComponent<RigidBody>() != body.get() &&
        clone->children().at(0)->children().at(0)->getComponent<Collider>()->bodyOwner() == clone->getComponent<RigidBody>(),
        "Cloned collider still refers to original owner");
    check(!validateNodeComponents(*clone).empty(), "Detached body did not report invalid placement");

    auto nested = childOf(*fixture.root, "Nested");
    nested->addComponent(new Domain());
    auto surface = childOf(*nested, "Nested surface");
    surface->addComponent(new Collider());
    {
        bg2e_composer::SimulationSession session(fixture.root);
        auto copy = session.preview->children().at(0);
        auto& world = session.world(0);
        auto handle = session.body(*copy);
        auto shape = world.shape(handle);
        const auto& parts = std::get<Compound>(shape->geometry());
        check(parts.size() == 2 && std::get<Box>(parts.front().shape->geometry()).size.x == 2 &&
            std::get<Box>(parts.back().shape->geometry()).size.x == 1 &&
            parts.back().localPose.position == glm::dvec3(3, -1, 0), "Compound scale or offset applied incorrectly");
        check(glm::length(world.state(handle).pose.position - glm::dvec3(0, 3, 0)) < 1e-5,
            "Centre of mass displaced the owner");
        auto nestedHandle = session.body(*session.preview->children().at(1)->children().at(0));
        check(!world.contains(nestedHandle) && session.world(1).contains(nestedHandle), "Nested surface escaped domain");

        auto* copiedPart = copy->children().at(0)->children().at(0)->getComponent<Collider>();
        auto invalid = dimensions;
        invalid.size.x = -1;
        rejects([&]
        {
            copiedPart->setSettings(invalid);
        });
        check(copiedPart->settings() == dimensions, "Failed edit changed dimensions");
        invalid = dimensions;
        invalid.kind = Collider::Kind::Sphere;
        copiedPart->setSettings(invalid);
        rejects([&]
        {
            session.advance(world.stepSeconds());
        });
        check(world.contains(handle) && world.shape(handle) == shape, "Failed rebuild replaced the live shape");
        auto larger = dimensions;
        larger.size.x = 1;
        copiedPart->setSettings(larger);
        session.advance(world.stepSeconds());
        auto replacement = session.body(*copy);
        check(!world.contains(handle) && world.contains(replacement) &&
            std::get<Compound>(world.shape(replacement)->geometry()).front().shape == parts.front().shape,
            "Rebuild did not preserve the unchanged piece");
        // Total volume is 2 + 4 cubic metres at 4 kg/m³.
        world.applyImpulse(replacement, {24, 0, 0});
        check(std::abs(world.state(replacement).linearVelocity.x - 1) < 1e-4f,
            "Density was not reapplied after a shape change");
        check(copy->transform()->scaleValue() == glm::vec3(2, 1, 1) && copy->transform()->translation().y < 3,
            "Dynamic writeback lost scale or pose");
    }
    check(leg->getComponent<Collider>() == part.get() && part->settings() == dimensions &&
        owner->transform()->translation().y == 3, "Preview modified authored geometry");

    pivot->removeChild(leg);
    nested->addChild(leg);
    check(!part->bodyOwner() && part->domain() == nested->getComponent<Domain>(), "Reparent kept old owner");
    leg->removeComponent(part);
    leg->addComponent(part);
    bg2e_composer::SimulationSession reopened(fixture.root);
    auto& outer = reopened.world(0);
    check(std::get<Compound>(outer.shape(reopened.body(*reopened.preview->children().at(0)))->geometry()).size() == 1,
        "Reparented collider remained in the original compound");
}

void sceneMotion()
{
    Fixture fixture;
    auto parent = childOf(*fixture.root, "Floor parent");
    auto floor = childOf(*parent, "Floor", {0, -0.5f, 0});
    auto box = std::make_shared<Collider>();
    Collider::Settings surface;
    surface.size = {20, 1, 20};
    box->setSettings(surface);
    floor->addComponent(box);
    auto ball = childOf(*fixture.root, "Ball", {0, 4, 0});
    ball->addComponent(new RigidBody());
    auto sphere = std::make_shared<Collider>();
    Collider::Settings round;
    round.kind = Collider::Kind::Sphere;
    sphere->setSettings(round);
    ball->addComponent(sphere);
    // A domain below a rigid owner must cut off that owner's collider search.
    auto nested = childOf(*ball, "Independent domain");
    nested->addComponent(new Domain());
    auto inside = childOf(*nested, "Independent surface");
    inside->addComponent(new Collider());
    check(!inside->getComponent<Collider>()->bodyOwner(), "Collider crossed a nested domain boundary");
    auto platform = childOf(*fixture.root, "Platform", {5, 2, 0});
    auto driver = std::make_shared<RigidBody>();
    RigidBody::Settings motion;
    motion.mode = RigidBody::Mode::Kinematic;
    driver->setSettings(motion);
    platform->addComponent(driver);
    platform->addComponent(new Collider());

    bg2e_composer::SimulationSession session(fixture.root);
    const auto& nodes = session.preview->children();
    auto& world = session.world(0);
    auto ballShape = world.shape(session.body(*nodes[1]));
    check(std::get<Compound>(ballShape->geometry()).size() == 1 &&
        session.world(1).contains(session.body(*nodes[1]->children().at(0)->children().at(0))),
        "Nested collider was registered on the outer rigid body");
    auto ground = session.body(*nodes[0]->children().at(0));
    auto groundShape = world.shape(ground);
    nodes[0]->transform()->setTranslation(0, 1, 0);
    nodes[0]->transform()->setEulerRotation({0, 45, 0});
    nodes[2]->transform()->setTranslation(6, 2, 0);
    session.advance(world.stepSeconds());
    check(world.shape(ground) == groundShape && world.state(ground).pose.position.y == 0.5 &&
        std::abs(world.state(ground).pose.orientation.y) > 0.3f,
        "Inherited translation failed to reposition a static shape");
    check(std::abs(world.state(session.body(*nodes[2])).pose.position.x - 6) < 1e-4,
        "Kinematic target was not synchronized");
    for (int i = 0; i < 180; ++i)
    {
        session.advance(world.stepSeconds());
    }
    check(std::abs(nodes[1]->transform()->translation().y - 1.5f) < 0.04f &&
        ball->transform()->translation().y == 4, "Dynamic body missed the moved static floor");
}

std::shared_ptr<Node> movingBox(Node& domain, const char* name, glm::vec3 velocity)
{
    auto node = childOf(domain, name);
    auto body = std::make_shared<RigidBody>();
    RigidBody::Settings settings;
    settings.linearVelocity = velocity;
    settings.linearDamping = 0;
    settings.angularDamping = 0;
    settings.friction = 1;
    body->setSettings(settings);
    node->addComponent(body);
    node->addComponent(new Collider());
    return node;
}

void descendantRigidBodies()
{
    Fixture fixture;
    fixture.root->getComponent<Domain>()->setGravity(glm::vec3(0));
    auto group = childOf(*fixture.root, "Group", {3, 2, 1});
    group->transform()->rotate(glm::radians(90.0f), 0, 1, 0);
    auto pivot = childOf(*group, "Pivot", {2, 0, 0});
    auto body = movingBox(*pivot, "Body", {1, 0, 0});
    body->transform()->setTranslation(0, 2, 0);
    auto child = movingBox(*body, "Independent body", {0, 0, 1});
    child->transform()->setTranslation(0, 5, 0);
    auto platform = movingBox(*pivot, "Platform", glm::vec3(0));
    platform->transform()->setTranslation(10, 0, 0);
    auto motion = platform->rigidBody()->settings();
    motion.mode = RigidBody::Mode::Kinematic;
    platform->rigidBody()->setSettings(motion);
    auto target = childOf(*fixture.root, "Destination", {20, 0, 0});
    target->addComponent(new Domain());
    target->getComponent<Domain>()->setGravity(glm::vec3(0));
    check(validateNodeComponents(*body).empty() && validateNodeComponents(*child).empty(),
        "Descendant rigid bodies failed scene validation");
    const auto initial = fixture.root->physicsDomain()->relativePosition(body.get());
    check(glm::distance(glm::vec3(body->rigidBody()->frame().pose.position), initial) < 1e-5f,
        "Rigid body frame omitted intermediate transforms");
    bg2e_composer::SimulationSession session(fixture.root);
    auto& world = session.world(0);
    auto* copy = session.rigidOwners().at(0);
    auto* independent = session.rigidOwners().at(1);
    auto* driven = session.rigidOwners().at(2);
    auto* groupCopy = copy->parent()->parent();
    const auto handle = session.body(*copy);
    const auto childHandle = session.body(*independent);
    const auto platformHandle = session.body(*driven);
    check(glm::distance(glm::vec3(world.state(handle).pose.position), initial) < 1e-5f,
        "Solver initialized the body in its parent's frame");
    check(glm::distance(glm::vec3(world.state(childHandle).pose.position), child->worldPosition()) < 1e-5f &&
        std::get<Compound>(world.shape(handle)->geometry()).size() == 1,
        "Independent descendant was merged into its ancestor body");
    const auto platformStart = glm::vec3(world.state(platformHandle).pose.position);
    groupCopy->transform()->translate({2, 0, 0});
    const auto platformTarget = driven->worldPosition();
    session.advance(world.stepSeconds());
    check(glm::distance(copy->worldPosition(), glm::vec3(world.state(handle).pose.position)) < 1e-4f &&
        glm::distance(independent->worldPosition(), glm::vec3(world.state(childHandle).pose.position)) < 1e-4f,
        "Dynamic writeback inherited the movement of an ancestor");
    check(glm::distance(glm::vec3(world.state(platformHandle).pose.position), platformTarget) < 1e-4f,
        "Kinematic target omitted its ancestor movement");
    session.drivePlatform(*driven, {2, 0, 0});
    for (int tick = 0; tick < 120; ++tick)
    {
        session.advance(world.stepSeconds());
    }
    check(glm::distance(glm::vec3(world.state(platformHandle).pose.position),
        platformTarget + glm::vec3(2, 0, 0)) < 1e-3f && platformStart != platformTarget,
        "Driven platform did not move along the domain axis");
    const auto original = groupCopy->transform()->matrix();
    const auto local = copy->transform()->matrix();
    groupCopy->transform()->setScale(0);
    session.advance(world.stepSeconds());
    check(world.contains(handle) && copy->transform()->matrix() == local,
        "Singular ancestor replaced the live body or changed its local matrix");
    groupCopy->transform()->setMatrix(original);
    session.advance(world.stepSeconds());
    check(glm::distance(copy->worldPosition(), glm::vec3(world.state(handle).pose.position)) < 1e-4f,
        "Body did not recover after restoring an ancestor transform");
    const auto beforeTransfer = independent->worldPosition();
    session.transfer(*independent, 1);
    check(independent->parent() == &session.domainNode(1) && !world.contains(childHandle) &&
        glm::distance(independent->worldPosition(), beforeTransfer) < 1e-4f,
        "Transfer of a nested body changed its world position or ownership");
    check(body->parent() == pivot.get() && child->parent() == body.get(),
        "Simulation changed the authored hierarchy");

    auto destinationGroup = childOf(*target, "Destination group", {1, 2, 3});
    destinationGroup->transform()->rotate(glm::radians(45.0f), 0, 1, 0);
    const auto authoredPosition = child->worldPosition();
    const auto authoredMatrix = child->transform()->matrix();
    bg2e_composer::AuthoredTransfer change(child, *destinationGroup);
    body->removeChild(child);
    destinationGroup->addChild(child);
    change.apply(true);
    check(glm::distance(child->worldPosition(), authoredPosition) < 1e-4f,
        "Authored transfer between grouped bodies changed world position");
    destinationGroup->removeChild(child);
    body->addChild(child);
    change.apply(false);
    check(child->transform()->matrix() == authoredMatrix,
        "Authored transfer did not restore the nested local matrix");
}

void domainFrequencies()
{
    using Frequency = Domain::UpdateFrequency;
    Fixture fixture;
    auto* outer = fixture.root->getComponent<Domain>();
    outer->setGravity(glm::vec3(0));
    outer->setUpdateFrequency(Frequency::Hz30);
    movingBox(*fixture.root, "Slow", {1, 0, 0});
    const Frequency rates[]{Frequency::Hz60, Frequency::Hz120, Frequency::Hz240};
    for (auto rate : rates)
    {
        auto node = childOf(*fixture.root, "Independent");
        auto domain = std::make_shared<Domain>();
        domain->setGravity(glm::vec3(0));
        domain->setUpdateFrequency(rate);
        node->addComponent(domain);
        movingBox(*node, "Moving", {1, 0, 0});
    }

    Domain restored;
    restored.deserialize(outer->serialize({}), {});
    check(restored.updateFrequency() == Frequency::Hz30, "Domain frequency lost on save");
    restored.setUpdateFrequency(static_cast<Frequency>(45));
    check(restored.updateFrequency() == Frequency::Hz30, "Invalid domain frequency was accepted");
    auto legacy = outer->serialize({});
    legacy->objectValue().erase("updateFrequency");
    restored.deserialize(legacy, {});
    check(restored.updateFrequency() == Frequency::Hz60, "Legacy domain frequency did not default to 60 Hz");

    bg2e_composer::SimulationSession session(fixture.root);
    check(session.domainCount() == 4, "Missing independent frequency domains");
    const auto fastestStep = session.world(3).stepSeconds();
    for (int tick = 1; tick <= 8; ++tick)
    {
        session.advance(fastestStep);
        for (size_t i = 0; i < session.domainCount(); ++i)
        {
            const int divisor = 8 >> i;
            auto& world = session.world(i);
            check(world.stepSeconds() == fastestStep * divisor, "Domain frequency did not reach its world");
            auto* box = session.rigidOwners().at(i);
            const auto state = world.state(session.body(*box));
            const auto expected = (tick / divisor) * world.stepSeconds();
            check(std::abs(state.pose.position.x - expected) < 1e-5,
                "Domain did not advance at its own frequency");
        }
    }
}

void domainScheduling()
{
    Fixture fixture;
    fixture.root->getComponent<Domain>()->setGravity(glm::vec3(0));
    auto camera = childOf(*fixture.root, "Preview camera");
    camera->addComponent(fixture.root->camera()->clone());
    fixture.scene.setMainCamera(camera->camera());
    // Coincident boxes would separate if domain boundaries leaked. Use more
    // domains than the worker budget and compare every published pose.
    movingBox(*fixture.root, "Outer", {1, 0, 0});
    for (int i = 1; i < 6; ++i)
    {
        auto node = childOf(*fixture.root, "Independent");
        auto domain = std::make_shared<Domain>();
        domain->setGravity(glm::vec3(0));
        node->addComponent(domain);
        movingBox(*node, "Inner", {float(i + 1), 0, 0});
    }
    bg2e_composer::SimulationSession session(fixture.root);
    const auto step = session.world(0).stepSeconds();
    session.advance(3);
    session.advance(step * 0.5f);
    check(session.domainCount() == 6, "Missing concurrent domain");
    for (size_t i = 0; i < session.domainCount(); ++i)
    {
        auto* box = session.rigidOwners().at(i);
        const auto state = session.world(i).state(session.body(*box));
        check(std::abs(state.pose.position.x - (i + 1) * 8 * step) < 1e-5 &&
            glm::length(glm::vec3(state.pose.position) - box->transform()->translation()) < 1e-5f,
            "Unbounded catch-up, cross-domain collision or unsynchronized publication");
    }
    session.advance(step * 0.5f);
    auto& domain = session.domainNode(1);
    auto* box = session.rigidOwners().at(1);
    auto& world = session.world(1);
    auto handle = session.body(*box);
    auto* frame = domain.getComponent<Domain>();
    frame->setSuspensionDistance(10);
    session.moveDomain(1, 10, 0);
    session.advance(step);
    check(!session.suspended(1), "Suspended at the threshold");
    const auto position = world.state(handle).pose.position;
    session.moveDomain(1, 0.25f, 0);
    session.advance(10);
    session.moveDomain(1, -0.5f, 0);
    session.advance(10);
    check(session.suspended(1) && world.state(handle).pose.position == position &&
        session.rigidOwners()[0]->transform()->translation().x > 0.4f, "Suspension leaked or oscillated");
    auto* piece = box->getComponent<Collider>();
    auto larger = piece->settings();
    larger.size.x = 2;
    piece->setSettings(larger);
    session.moveDomain(1, -0.5f, 0);
    session.advance(10);
    auto next = session.body(*box);
    check(!session.suspended(1) && !world.contains(handle) && world.contains(next) &&
        std::abs(world.state(next).pose.position.x - position.x - 2 * step) < 1e-5,
        "Resume skipped edits or integrated paused time");
    session.moveDomain(1, 10, 0);
    session.setSuspensionAnchor(box->shared_from_this());
    session.advance(step);
    check(!session.suspended(1), "Occupied domain was suspended");
    session.setSuspensionAnchor({});
    session.advance(step);
    check(session.suspended(1), "Unoccupied domain stayed pinned");
    frame->setSuspensionDistance(0);
    session.advance(step);
    check(!session.suspended(1), "Zero should disable suspension");
    session.domainNode(0).getComponent<Domain>()->setSuspensionDistance(1);
    session.moveCamera(-2);
    session.advance(step);
    check(session.suspended(0) && !session.suspended(1), "Camera distance paused an independent child domain");
    session.moveCamera(2);
    session.advance(step);
    check(!session.suspended(0) && camera->worldPosition() == glm::vec3(0), "Preview camera leaked into editing");
}

void domainTransfer()
{
    Fixture fixture;
    fixture.root->getComponent<Domain>()->setGravity(glm::vec3(0));
    auto target = childOf(*fixture.root, "Target", {5, 0, -2});
    target->addComponent(new Domain());
    target->getComponent<Domain>()->setGravity(glm::vec3(0));
    target->transform()->rotate(glm::radians(90.0f), 0, 1, 0);
    auto box = movingBox(*fixture.root, "Traveller", {2, 1, -1});
    auto* rigid = box->getComponent<RigidBody>();
    auto settings = rigid->settings();
    settings.angularVelocity = {0.5f, 1, 0};
    rigid->setSettings(settings);
    auto nested = childOf(*box, "Cycle");
    nested->addComponent(new Domain());
    {
        bg2e_composer::SimulationSession session(fixture.root);
        auto* copy = session.rigidOwners().at(0);
        auto& source = session.world(0);
        auto& destination = session.world(1);
        auto previous = session.body(*copy);
        auto shape = source.shape(previous);
        session.advance(source.stepSeconds());
        session.moveDomain(1, 1, 15);
        const auto state = source.state(previous);
        const auto original = copy->worldMatrix();
        rejects([&]
        {
            session.transfer(*copy, 2);
        });
        check(source.contains(previous) && copy->parent() == session.preview.get() &&
            copy->worldMatrix() == original, "Failed transfer did not roll back");
        // Even a stale preview transform must not replace the solved origin.
        copy->transform()->setTranslation(100, 0, 0);
        session.transfer(*copy, 1);
        auto transferred = session.body(*copy);
        const auto converted = destination.state(transferred);
        const glm::mat3 axes(session.domainNode(1).worldMatrix());
        check(!source.contains(previous) && destination.shape(transferred) == shape &&
            copy->parent() == &session.domainNode(1), "Body ownership or shared shape lost");
        for (int i = 0; i < 4; ++i)
        {
            check(glm::length(original[i] - copy->worldMatrix()[i]) < 1e-4f, "Transfer jumped in world space");
        }
        check(glm::length(axes * converted.linearVelocity - state.linearVelocity) < 1e-4f &&
            glm::length(axes * converted.angularVelocity - state.angularVelocity) < 1e-4f,
            "Transfer failed to rotate both velocities");
        session.moveDomain(1, 3, 30);
        session.advance(source.stepSeconds());
        const auto moved = destination.state(transferred);
        check(glm::length(moved.linearVelocity - converted.linearVelocity) < 1e-4f &&
            glm::length(glm::vec3(moved.pose.position) - copy->transform()->translation()) < 1e-4f,
            "Transport induced inertia or lost the destination owner index");
        session.transfer(*copy, 0);
        check(source.contains(session.body(*copy)) && !destination.contains(transferred), "Return transfer failed");

        // Force sleep explicitly so this regression does not depend on the
        // solver's settling time. The destination has no supporting floor.
        source.setAwake(session.body(*copy), false);
        check(!source.state(session.body(*copy)).active, "Transfer source did not sleep");
        destination.setGravity({0, -9.8f, 0});
        const auto start = copy->worldPosition();
        session.transfer(*copy, 1);
        const auto falling = session.body(*copy);
        check(destination.state(falling).active && glm::distance(start, copy->worldPosition()) < 1e-4f,
            "Sleeping body did not wake at the same world position after transfer");
        session.advance(destination.stepSeconds());
        check(destination.state(falling).linearVelocity.y < 0 && copy->worldPosition().y < start.y,
            "Transferred body ignored destination gravity");
    }
    check(box->parent() == fixture.root.get() && box->transform()->matrix() == glm::mat4(1) &&
        rigid->settings() == settings, "Transfer changed the authored scene");

    // Exercise the same transform memento used by EditNodes, including a node
    // whose authored transform is implicit.
    auto implicit = std::make_shared<Node>("Implicit");
    implicit->addComponent(rigid->clone());
    fixture.root->addChild(implicit);
    bg2e_composer::AuthoredTransfer change(implicit, *target);
    for (int i = 0; i < 2; ++i)
    {
        fixture.root->removeChild(implicit);
        target->addChild(implicit);
        change.apply(true);
        check(glm::length(implicit->worldPosition()) < 1e-4f &&
            glm::length(glm::mat3(target->worldMatrix()) *
                implicit->getComponent<RigidBody>()->settings().linearVelocity - settings.linearVelocity) < 1e-4f,
            "Authored reparent changed the world frame");
        target->removeChild(implicit);
        fixture.root->addChild(implicit);
        change.apply(false);
        check(!implicit->transform() && implicit->getComponent<RigidBody>()->settings() == settings,
            "Reparent undo changed implicit transform or initial velocities");
    }
}

void locomotion(const Runtime& runtime)
{
    World world(runtime);
    BodySettings floor{runtime.createShape(Box{{20, 1, 10}})};
    floor.pose.position.y = -0.5;
    world.createBody(floor);
    const auto actor = world.createCharacter({}, {0, 2, 0});
    const auto state = [&] { return world.characterState(actor); };
    const auto ticks = [&](int count)
    {
        for (int i = 0; i < count; ++i)
        {
            world.step();
        }
    };
    world.setCharacterIntent(actor, {{0, 0}, true});
    ticks(1);
    check(state().velocity.y < 0 && !state().grounded, "Air jump accepted");
    ticks(80);
    check(state().grounded && std::abs(state().feet.y) < 0.03, "Character failed to settle at its feet");
    world.setCharacterIntent(actor, {{0, 0}, true});
    world.setCharacterIntent(actor, {{0, 0}, false});
    ticks(6);
    check(state().feet.y > 0.3 && !state().grounded, "Supported jump failed");
    const auto rising = state().velocity.y;
    world.setCharacterIntent(actor, {{0, 0}, true});
    ticks(1);
    check(state().velocity.y < rising, "Second jump fired in flight");
    ticks(100);
    check(state().grounded, "Consumed edge fired again at landing");

    BodySettings step{runtime.createShape(Box{{3, 0.18f, 4}})};
    step.pose.position = {2.5, 0.09, 0};
    world.createBody(step);
    world.setCharacterIntent(actor, {{2, 0}, false});
    ticks(65);
    check(state().feet.x > 1.6 && std::abs(state().feet.y - 0.18) < 0.04, "Failed to climb a low step");
    world.setCharacterIntent(actor, {{-2, 0}, false});
    ticks(65);
    check(state().feet.x < 0.6 && std::abs(state().feet.y) < 0.04, "Failed to descend a step");

    BodySettings slope{runtime.createShape(Box{{8, 0.2f, 4}})};
    slope.pose.position = {-5, 4, 0};
    slope.pose.orientation = glm::angleAxis(glm::radians(60.0f), glm::vec3(0, 0, 1));
    world.createBody(slope);
    // Capsule bottom sphere center is 0.32 m above the feet including padding.
    world.teleportCharacter(actor, {-5, 4.52, 0});
    check(!state().grounded && glm::length(state().velocity) == 0, "Teleport retained stale motion or support");
    world.setCharacterIntent(actor, {{0, 0}, true});
    ticks(18);
    check(!state().grounded && state().feet.y < 4.5 && state().feet.x < -5.01, "Steep slope supported a jump");
    world.teleportCharacter(actor, {0, 0, 0});
    check(state().grounded, "Teleport did not reacquire support");
    world.destroyCharacter(actor);
    rejects([&] { state(); });
}

void characterPlatform(const Runtime& runtime)
{
    World world(runtime);
    BodySettings platform{runtime.createShape(Box{{6, 1, 6}}), Motion::Kinematic};
    platform.pose.position.y = -0.5;
    const auto body = world.createBody(platform);
    const auto actor = world.createCharacter({}, {0, 0, 0});
    const auto tick = [&]
    {
        platform.pose.position += glm::dvec3(1, 0.5, 0) * double(world.stepSeconds());
        world.setKinematicTarget(body, platform.pose);
        world.step();
    };
    for (int i = 0; i < 30; ++i)
    {
        tick();
    }
    const auto ride = world.characterState(actor);
    check(ride.grounded && glm::distance(ride.feet, glm::dvec3(0.5, 0.25, 0)) < 0.06 &&
        std::abs(ride.supportVelocity.x - 1) < 0.02, "Moving support did not carry character");
    world.setCharacterIntent(actor, {{0, 0}, true});
    tick();
    const auto launch = world.characterState(actor);
    check(launch.velocity.y > 5.2f && launch.velocity.y < 5.5f, "Jump missed upward platform velocity");
    for (int i = 0; i < 12; ++i)
    {
        world.step();
    }
    const auto air = world.characterState(actor);
    check(!air.grounded && std::abs(air.velocity.x - 1) < 0.02 &&
        std::abs(air.feet.x - launch.feet.x - 0.2) < 0.02, "Support velocity lost or added twice");
}

class SimulationListener final : public bg2e::scene::Component {
public:
    BG2E_COMPONENT_TYPE_NAME("SimulationListener");

    std::shared_ptr<bg2e::scene::Component> clone() const override
    {
        return std::make_shared<SimulationListener>();
    }

    void simulationStarted() override
    {
        ++starts;
        if (failStart)
        {
            throw std::invalid_argument("Rejected listener startup");
        }
    }
    void simulationStopped() noexcept override
    {
        ++stops;
    }

    void mouseCaptureLost() noexcept override
    {
        ++losses;
    }
    void keyDown(const bg2e::app::KeyEvent&) override
    {
        ++presses;
    }
    void keyUp(const bg2e::app::KeyEvent&) override
    {
        ++releases;
    }
    void relativeMouseMove(int dx, int dy) override
    {
        motion += glm::ivec2(dx, dy);
    }
    void simulationUpdate(float delta) override
    {
        ++updates;
        frameDelta = delta;
        stepsAtUpdate = steps;
    }
    void beforePhysicsStep(float) override
    {
        ++steps;
    }

    void afterPhysicsStep(float) override
    {
        ++completedSteps;
    }

    unsigned updates = 0;
    float frameDelta = 0;
    unsigned stepsAtUpdate = 0;
    unsigned completedSteps = 0;
    unsigned starts = 0;
    unsigned stops = 0;
    bool failStart = false;
    unsigned losses = 0;
    unsigned presses = 0;
    unsigned releases = 0;
    glm::ivec2 motion{0};
    unsigned steps = 0;
};

class CollisionListener final : public bg2e::scene::Component {
public:
    BG2E_COMPONENT_TYPE_NAME("CollisionListener");

    std::shared_ptr<bg2e::scene::Component> clone() const override
    {
        return std::make_shared<CollisionListener>();
    }

    void afterPhysicsStep(float) override
    {
        ++steps;
    }

    void onCollisionEnter(std::weak_ptr<Node> self, std::weak_ptr<Node> other,
        const bg2e::scene::CollisionInfo& info) override
    {
        check(thread == std::this_thread::get_id() && self.lock().get() == ownerNode() &&
            other.lock().get() == expected, "Collision delivered to the wrong node or thread");
        events.push_back(info);
        deliveredAt = steps;
    }

    Node* expected = nullptr;
    unsigned steps = 0;
    unsigned deliveredAt = 0;
    std::vector<bg2e::scene::CollisionInfo> events;
    const std::thread::id thread = std::this_thread::get_id();
};

void collisionSession()
{
    auto scene = std::make_shared<bg2e::scene::Scene>();
    auto root = std::make_shared<Node>("Domain");
    root->addComponent(new Domain());
    root->addComponent(bg2e::scene::TransformComponent::makeTranslated({0, 10, 0}));
    root->addComponent(new bg2e::scene::CameraComponent());
    root->camera()->setProjection(new bg2e::math::PerspectiveProjection());
    scene->setSceneRoot(root);
    scene->setMainCamera(root->camera());
    childOf(*root, "Parallel domain")->addComponent(new Domain());

    auto floor = childOf(*root, "Floor");
    auto surface = std::make_shared<Collider>();
    auto shape = surface->settings();
    shape.size = {8, 1, 8};
    surface->setSettings(shape);
    floor->addComponent(surface);
    auto target = childOf(*root, "Compound", {0, 0.99f, 0});
    auto rigid = std::make_shared<RigidBody>();
    auto motion = rigid->settings();
    motion.linearVelocity.y = -2;
    motion.triggerMask = 0;
    rigid->setSettings(motion);
    target->addComponent(rigid);
    childOf(*target, "Left", {-1, 0, 0})->addComponent(new Collider());
    childOf(*target, "Right", {1, 0, 0})->addComponent(new Collider());
    auto a = std::make_shared<CollisionListener>();
    auto b = std::make_shared<CollisionListener>();
    floor->addComponent(a);
    target->addComponent(b);
    a->expected = target.get();
    b->expected = floor.get();

    SimulationDelegate simulation;
    simulation.start(scene);
    auto& world = simulation.world(0);
    const auto dt = world.stepSeconds();
    const auto handle = simulation.body(*target);
    simulation.update(2 * dt);
    check(a->events.size() == 1 && b->events.size() == 1 && b->deliveredAt == 2,
        "Expected one deferred collision per body without sensors");
    const auto& hit = b->events.front();
    check(hit.normal.y > 0.99f && a->events.front().normal == -hit.normal &&
        hit.point == a->events.front().point && std::abs(hit.point.y - 10.5f) < 0.02f &&
        hit.relativeSpeed > 1.9f, "Incorrect collision point, normal or relative speed");

    world.setAwake(handle, false);
    simulation.update(2 * dt);
    world.setAwake(handle, true);
    simulation.update(dt);
    check(b->events.size() == 1, "Waking a resting body repeated the impact");
    world.setPose(handle, Pose{{0, 5, 0}});
    simulation.update(dt);
    world.setPose(handle, Pose{{0, 0.99, 0}});
    simulation.update(dt);
    check(a->events.size() == 2 && b->events.size() == 2, "Missing collision after separation");
}

class TriggerListener final : public bg2e::scene::Component {
public:
    BG2E_COMPONENT_TYPE_NAME("TriggerListener");

    std::shared_ptr<bg2e::scene::Component> clone() const override
    {
        return std::make_shared<TriggerListener>();
    }

    void afterPhysicsStep(float) override
    {
        ++steps;
        if (disableAfterStep == steps)
        {
            auto* trigger = ownerNode()->getComponent<bg2e::scene::TriggerComponent>();
            auto settings = trigger->settings();
            settings.triggerMask = 0;
            trigger->setSettings(settings);
        }
    }

    void onTriggerEnter(std::weak_ptr<Node> self, std::weak_ptr<Node> other) override
    {
        record(self, other, true);
    }
    void onTriggerExit(std::weak_ptr<Node> self, std::weak_ptr<Node> other) override
    {
        record(self, other, false);
    }

    std::vector<std::pair<bool, unsigned>> events;
    unsigned steps = 0;
    unsigned disableAfterStep = 0;
    Node* expected = nullptr;

private:
    const std::thread::id thread = std::this_thread::get_id();

    void record(std::weak_ptr<Node> self, std::weak_ptr<Node> other, bool entered)
    {
        check(thread == std::this_thread::get_id() && self.lock().get() == ownerNode() &&
            other.lock().get() == expected, "Trigger delivered to the wrong node or thread");
        events.emplace_back(entered, steps);
    }
};

class PrivateSensor final : public bg2e::scene::TriggerBaseComponent {
public:
    BG2E_COMPONENT_TYPE_NAME("PrivateSensor");

    std::shared_ptr<bg2e::scene::Component> clone() const override
    {
        return std::make_shared<PrivateSensor>();
    }

    Collider::Settings volume() const override
    {
        Collider::Settings shape;
        shape.offset.x = 5;
        return shape;
    }
    uint32_t triggerMask() const override
    {
        return 1;
    }

    Node* visitor = nullptr;
    std::vector<bool> events;

protected:
    void onSensorEnter(std::weak_ptr<Node> other) override
    {
        check(other.lock().get() == visitor, "Wrong private sensor visitor on enter");
        events.push_back(true);
    }
    void onSensorExit(std::weak_ptr<Node> other) override
    {
        check(other.lock().get() == visitor, "Wrong private sensor visitor on exit");
        events.push_back(false);
    }
};

void triggerSession()
{
    using Trigger = bg2e::scene::TriggerComponent;
    using Controller = bg2e::scene::CharacterControllerComponent;
    auto scene = std::make_shared<bg2e::scene::Scene>();
    auto root = std::make_shared<Node>("Domain");
    root->addComponent(new Domain());
    root->getComponent<Domain>()->setGravity(glm::vec3(0));
    root->addComponent(new bg2e::scene::CameraComponent());
    root->camera()->setProjection(new bg2e::math::PerspectiveProjection());
    scene->setSceneRoot(root);
    scene->setMainCamera(root->camera());
    childOf(*root, "Parallel domain")->addComponent(new Domain());
    auto zone = childOf(*root, "Zone");
    auto trigger = std::make_shared<Trigger>();
    zone->addComponent(trigger);
    auto settings = trigger->settings();
    settings.triggerMask = 0x80000001u;
    trigger->setSettings(settings);
    Trigger restored;
    restored.deserialize(bg2e::json::JsonParser(trigger->serialize({})->serialize()).parse(), {});
    const auto* type = bg2e::reflection::TypeRegistry::get().type(trigger->typeName());
    check(restored.settings() == settings && bg2e_composer::command::supportedComponent(restored) &&
        type && type->property("triggerMask") &&
        type->property("triggerMask")->type == bg2e::reflection::PropertyType::BitMask,
        "Trigger mask lost during serialization or registration");

    auto target = childOf(*root, "Compound");
    auto body = std::make_shared<RigidBody>();
    target->addComponent(body);
    childOf(*target, "Left", {-0.3f, 0, 0})->addComponent(new Collider());
    childOf(*target, "Right", {0.3f, 0, 0})->addComponent(new Collider());
    auto visitor = childOf(*root, "Visitor", {5, 0, 0});
    visitor->addComponent(new Controller());
    auto capsule = std::make_shared<Collider>();
    Collider::Settings shape;
    shape.kind = Collider::Kind::Capsule;
    capsule->setSettings(shape);
    childOf(*visitor, "Capsule", {0, 1, 0})->addComponent(capsule);
    auto sensor = std::make_shared<PrivateSensor>();
    sensor->visitor = visitor.get();
    zone->addComponent(sensor);
    check(zone->trigger() == trigger.get() && sensor->trigger() == trigger.get(),
        "A private sensor must not replace the conventional trigger");
    auto a = std::make_shared<TriggerListener>();
    auto b = std::make_shared<TriggerListener>();
    zone->addComponent(a);
    target->addComponent(b);
    a->expected = target.get();
    b->expected = zone.get();

    SimulationDelegate simulation;
    simulation.start(scene);
    auto& world = simulation.world(0);
    const auto dt = world.stepSeconds();
    const auto handle = simulation.body(*target);
    world.setAwake(handle, false);
    simulation.update(2 * dt);
    check(a->events == b->events && a->events.size() == 1 && a->events[0] == std::make_pair(true, 2u),
        "Sleeping compound must enter once after both ticks");
    check(sensor->events == std::vector<bool>{true}, "Private sensor did not independently detect the character");
    auto motion = body->settings();
    motion.triggerMask = 2;
    body->setSettings(motion);
    simulation.update(dt);
    check(world.contains(handle) && a->events.size() == 2 && !a->events.back().first,
        "Mask change failed to exit in place");
    motion.triggerMask = 0x80000000u;
    motion.mode = RigidBody::Mode::Kinematic;
    body->setSettings(motion);
    simulation.update(dt);
    check(a->events.size() == 3 && a->events.back().first, "Kinematic trigger missed layer 32");
    settings.offset.x = 5;
    trigger->setSettings(settings);
    auto character = visitor->getComponent<Controller>();
    auto layers = character->settings();
    layers.triggerMask = 0;
    character->setSettings(layers);
    simulation.update(dt);
    check(a->events == b->events && a->events.size() == 4 && !a->events.back().first,
        "Moving trigger failed to exit or ignored character mask");
    check(sensor->events == std::vector<bool>{true, false}, "Private sensor ignored the visitor mask");
    a->expected = visitor.get();
    layers.triggerMask = 1;
    character->setSettings(layers);
    simulation.update(dt);
    simulation.teleport(*visitor, {10, 0, 0});
    simulation.update(dt);
    check(a->events.size() == 6 && a->events[4].first && !a->events[5].first,
        "Virtual character trigger enter or exit missing");

    simulation.teleport(*visitor, {5, 0, 0});
    a->disableAfterStep = a->steps + 1;
    simulation.update(2 * dt);
    check(a->events.size() == 8 && a->events[6] == std::make_pair(true, a->steps) &&
        a->events[7] == std::make_pair(false, a->steps), "Lost an enter and exit within one frame");
    check(sensor->events == std::vector<bool>{true, false, true, false, true},
        "Conventional trigger mask changes leaked into private callbacks");

    zone->transform()->setMatrix(glm::scale(glm::mat4(1), glm::vec3(0, 1, 1)));
    simulation.update(dt);
    check(sensor->events.size() == 5, "A singular draft transform lost the previous sensor");
    zone->transform()->setMatrix(glm::scale(glm::mat4(1), glm::vec3(0.15f, 1, 1)));
    simulation.update(dt);
    check(sensor->events.size() == 6 && !sensor->events.back() && a->events.size() == 8,
        "Sensor failed to resume after a valid scale or broadcast a private exit");
}

void interactionSession()
{
    using Station = bg2e::scene::UIInteractionComponent;
    using Key = bg2e::app::KeyEvent;
    auto scene = std::make_shared<bg2e::scene::Scene>();
    auto root = std::make_shared<Node>("Domain");
    root->addComponent(new Domain());
    root->getComponent<Domain>()->setGravity(glm::vec3(0));
    auto zone = childOf(*root, "Station", {3, 1, 0});
    zone->transform()->setMatrix(glm::rotate(zone->transform()->matrix(), glm::radians(90.0f), glm::vec3(0, 1, 0)));
    zone->addComponent(new bg2e::scene::TriggerComponent());
    auto station = std::make_shared<Station>();
    zone->addComponent(station);
    station->setSize({2, 2, 2});
    station->setSize({0, 2, 2});
    check(station->size().x == 2, "A draft size replaced the last valid interaction volume");
    station->setSize({3, 2, 2});
    check(station->freeLookKey() == Key::KeyLeftAlt && station->transitionSeconds() == 0.5f,
        "Unexpected free look or transition default");
    station->setTransitionSeconds(0.75f);
    station->setTransitionSeconds(0.1f);
    station->setFreeLookKey(Key::KeyLeftShift);
    station->setFreeLookKey(Key::KeyEscape);
    Station restored;
    restored.deserialize(bg2e::json::JsonParser(station->serialize({})->serialize()).parse(), {});
    const auto* type = bg2e::reflection::TypeRegistry::get().type(station->typeName());
    check(restored.size() == station->size() && zone->trigger() && type && type->property("size") &&
        restored.transitionSeconds() == 0.75f && restored.freeLookKey() == Key::KeyLeftShift &&
        type->property("transitionSeconds") && type->property("freeLookKey") &&
        bg2e_composer::command::supportedComponent(restored), "Interaction registration or size round trip failed");

    auto listener = std::make_shared<SimulationListener>();
    root->addComponent(listener);
    auto visitor = childOf(*root, "Character", {3.5f, 0, 0});
    visitor->addComponent(new bg2e::scene::CharacterControllerComponent());
    auto capsule = std::make_shared<Collider>();
    Collider::Settings shape;
    shape.kind = Collider::Kind::Capsule;
    capsule->setSettings(shape);
    childOf(*visitor, "Capsule", {0, 1, 0})->addComponent(capsule);
    auto player = std::make_shared<bg2e::scene::PlayerControllerComponent>();
    visitor->addComponent(player);
    auto eyes = childOf(*visitor, "View", {0, 1.6f, 0});
    eyes->addComponent(new bg2e::scene::CameraComponent());
    eyes->camera()->setProjection(new bg2e::math::PerspectiveProjection());
    scene->setSceneRoot(root);
    scene->setMainCamera(eyes->camera());
    scene->setMainPlayer(nullptr);
    check(!Station::active(*scene), "Editing started an interaction");
    SimulationDelegate simulation;
    simulation.setShortcuts({.stop = {.key = Key::KeyEscape}});
    simulation.start(scene);
    const auto dt = simulation.world(0).stepSeconds();
    simulation.update(dt);
    check(!Station::active(*scene), "An inactive character took control");
    simulation.teleport(*visitor, {8, 0, 0});
    simulation.update(dt);
    scene->setActivePlayer(player.get());
    simulation.teleport(*visitor, {3.5, 0, 0});
    simulation.update(dt);
    const auto entry = visitor->transform()->matrix();
    const auto eyeOffset = eyes->transform()->matrix();
    check(Station::active(*scene) == station && !station->acceptsPanelInput() && entry[3].x == 3.5f,
        "Interaction skipped the entry transition");
    simulation.update(0.375f);
    const auto halfway = eyes->worldMatrix();
    check(std::abs(halfway[3].x - 3.25f) < 0.001f && std::abs(halfway[3].y - 1.3f) < 0.001f &&
        halfway[2].x > 0.6f && halfway[2].x < 0.8f, "Station camera did not interpolate the eye pose");
    simulation.update(0.375f);
    const auto pose = eyes->worldMatrix();
    check(station->acceptsPanelInput() && glm::length(glm::vec3(pose[3]) - glm::vec3(3, 1, 0)) < 0.001f &&
        pose[2].x > 0.999f, "Station alignment depends on the player's eye height");
    simulation.keyDown(Key::KeyW);
    simulation.relativeMouseMove(5, 2);
    simulation.keyUp(Key::KeyW);
    simulation.keyDown(Key::KeyEscape);
    simulation.keyDown(Key::KeyEscape);
    simulation.keyUp(Key::KeyEscape);
    check(!listener->presses && !listener->releases && listener->motion == glm::ivec2(0),
        "Station input reached the simulation graph");
    check(Station::active(*scene) && !station->acceptsPanelInput() && simulation.isRunning(),
        "Escape ended simulation or skipped the return transition");
    simulation.update(0.375f);
    check(std::abs(eyes->worldMatrix()[3].x - halfway[3].x) < 0.001f, "Return transition jumped");
    simulation.update(0.375f);
    check(!Station::active(*scene) && visitor->transform()->matrix() == entry && eyes->transform()->matrix() == eyeOffset,
        "Escape failed to restore the entry transforms");
    simulation.update(dt);
    check(!Station::active(*scene), "Interaction restarted without a new entry");
    simulation.teleport(*visitor, {8, 0, 0});
    simulation.update(dt);
    simulation.teleport(*visitor, {3.5, 0, 0});
    simulation.update(dt);
    check(Station::active(*scene) == station, "Interaction failed to restart on re-entry");
    simulation.update(0.25f);
    const auto interrupted = eyes->worldMatrix();
    simulation.keyDown(Key::KeyEscape);
    simulation.keyUp(Key::KeyEscape);
    check(eyes->worldMatrix() == interrupted, "Interrupting entry snapped the camera");
    simulation.update(0.75f);
    check(!Station::active(*scene) && visitor->transform()->matrix() == entry && eyes->transform()->matrix() == eyeOffset,
        "Interrupted entry failed to restore transforms");
    simulation.teleport(*visitor, {8, 0, 0});
    simulation.update(dt);
    simulation.teleport(*visitor, {3.5, 0, 0});
    simulation.update(dt);
    zone->setDisabled();
    simulation.update(dt);
    check(!Station::active(*scene), "Disabled station retained input");
    simulation.keyDown(Key::KeyEscape);
    simulation.keyUp(Key::KeyEscape);
    check(!simulation.isRunning(), "Escape was still reserved after release");
}

void cameraAndPlayerSession()
{
    using namespace bg2e::scene;
    auto root = std::make_shared<Node>("Document");
    auto scene = std::make_shared<Scene>();
    scene->setSceneRoot(root);
    auto view = childOf(*root, "Orbit");
    view->addComponent(new CameraComponent());
    view->camera()->setProjection(new bg2e::math::PerspectiveProjection());
    auto orbit = std::make_shared<OrbitCameraComponent>();
    orbit->setDistance(8);
    orbit->setWheelSpeed(1);
    view->addComponent(orbit);
    scene->setMainCamera(view->camera());
    auto external = childOf(*root, "External view");
    auto player = std::make_shared<PlayerControllerComponent>();
    external->addComponent(player);
    auto other = childOf(*root, "Own view");
    auto second = std::make_shared<PlayerControllerComponent>();
    other->addComponent(second);
    other->addChild(view->clone());
    auto cachedView = other->children().front();
    check(second->camera() == cachedView->camera() && second->camera() == cachedView->camera(),
        "Player camera lookup failed");
    cachedView->setDisabled();
    check(!second->camera(), "Disabled camera remained cached");
    cachedView->setEnabled();
    check(second->camera() == cachedView->camera(), "Re-enabled camera was not resolved");
    other->addComponent(new CameraComponent());
    check(second->camera() == cachedView->camera(), "Unconfigured camera shadowed a usable view");
    other->camera()->setProjection(new bg2e::math::PerspectiveProjection());
    check(second->camera() == other->camera(), "New owner projection did not take precedence");
    other->removeComponent(other->camera()->shared_from_this());
    other->removeChild(cachedView);
    check(!second->camera(), "Detached camera remained cached");
    other->addChild(cachedView);
    check(second->camera() == cachedView->camera(), "Reattached camera was not resolved");
    using bg2e_composer::SceneChoice;
    using bg2e_composer::command::scene::SetSceneChoice;
    SetSceneChoice selectPlayer(root, external, SceneChoice::MainPlayer);
    check(selectPlayer.execute().accepted() && scene->mainPlayer() == player.get() &&
        selectPlayer.undo().accepted() && !scene->hasPlayerSelection() &&
        selectPlayer.redo().accepted() && scene->mainPlayer() == player.get(),
        "Player history lost the automatic selection or the chosen player");
    SetSceneChoice clearPlayer(root, {}, SceneChoice::NoPlayer);
    check(clearPlayer.execute().accepted() && scene->hasPlayerSelection() && !scene->mainPlayer() &&
        clearPlayer.undo().accepted() && scene->mainPlayer() == player.get(),
        "Undo did not restore the configured player");
    auto alternate = other->children().front();
    SetSceneChoice selectCamera(root, alternate, SceneChoice::MainCamera);
    check(selectCamera.execute().accepted() && scene->mainCamera() == alternate->camera() &&
        selectCamera.undo().accepted() && scene->mainCamera() == view->camera() &&
        selectCamera.redo().accepted() && scene->mainCamera() == alternate->camera() &&
        selectCamera.undo().accepted() && scene->mainCamera() == view->camera(),
        "Camera history did not restore the configured view");
    other->setEnabled(false);
    SetSceneChoice disabledCamera(root, alternate, SceneChoice::MainCamera);
    check(!disabledCamera.execute().accepted() && scene->mainCamera() == view->camera(),
        "A camera under a disabled parent replaced the configured view");
    other->setEnabled(true);
    auto firstListener = std::make_shared<SimulationListener>();
    auto secondListener = std::make_shared<SimulationListener>();
    external->addComponent(firstListener);
    other->addComponent(secondListener);
    {
        bg2e_composer::SimulationSession session(root);
        auto* running = session.scene();
        auto* selected = running->configuredMainCamera();
        check(running->isSimulating() && !scene->isSimulating() && !session.domainCount(),
            "Isolated simulation should work without domains");
        check(running->activePlayer() && !running->activePlayer()->camera() && running->mainCamera() == selected,
            "Player without a camera lost the configured view");
        auto* controller = selected->ownerNode()->getComponent<OrbitCameraComponent>();
        check(controller && controller != orbit.get(), "Orbit controller was not isolated");
        const auto distance = controller->distance();
        InputVisitor input;
        input.mouseWheel(session.preview.get(), 0, 1);
        controller->update(1);
        check(controller->distance() != distance && orbit->distance() == distance, "Orbit input leaked or was lost");
        running->setActivePlayer(running->players().at(1));
        check(running->mainCamera() != selected && running->configuredMainCamera() == selected,
            "Runtime camera change overwrote document selection");
        running->setActivePlayer(nullptr);
        check(running->mainCamera() == selected, "Clearing player lost document camera");
    }
    SimulationDelegate simulation;
    simulation.start(scene);
    check(scene->activePlayer() == player.get(), "Standalone simulation lost the configured player");
    using Key = bg2e::app::KeyEvent;
    simulation.keyDown(Key::KeyEscape);
    simulation.keyUp(Key::KeyEscape);
    check(simulation.isRunning(), "Escape was bound by default");
    InputVisitor notification;
    notification.mouseCaptureLost(root.get());
    check(firstListener->losses == 1 && secondListener->losses == 1, "Capture loss missed a listener");
    simulation.setShortcuts({.stop = {.key = Key::KeyEscape},
        .releaseCursor = {.key = Key::KeyEscape, .cmdOrCtrlModifier = true}});
#if defined(__APPLE__)
    constexpr auto modifier = Key::KeyLeftSuper;
#else
    constexpr auto modifier = Key::KeyLeftControl;
#endif
    simulation.keyDown(modifier);
    simulation.keyDown(Key::KeyEscape);
    simulation.keyUp(modifier);
    simulation.keyUp(Key::KeyEscape);
    check(simulation.isRunning() && scene->activePlayer() == player.get(),
        "Cursor release stopped the session or changed players");
    simulation.relativeMouseMove(4, -2);
    const float step = WorldSettings{}.stepSeconds;
    simulation.update(step / 2);
    check(firstListener->updates == 1 && firstListener->frameDelta == step / 2 &&
        firstListener->steps == 0, "Frame update required a fixed step");
    simulation.update(2 * WorldSettings{}.stepSeconds);
    check(firstListener->updates == 2 && secondListener->updates == 2 &&
        firstListener->frameDelta == 2 * step && firstListener->stepsAtUpdate == 0 &&
        firstListener->completedSteps == 2, "Expected one frame update before both fixed steps");
    check(firstListener->motion == glm::ivec2(4, -2) && secondListener->motion == firstListener->motion &&
        firstListener->steps == 2 && secondListener->steps == 2, "Graph listeners missed input or fixed updates");
    simulation.keyDown(Key::KeyEscape);
    simulation.keyUp(Key::KeyEscape);
    check(!simulation.isRunning() && firstListener->presses == 4 && firstListener->releases == 4 &&
        secondListener->presses == 4 && secondListener->releases == 4,
        "Shortcut dispatch bypassed the graph or failed to stop");
    check(!scene->isSimulating() && !scene->activePlayer(), "Stop retained simulation state");
    check(firstListener->starts == 1 && secondListener->starts == 1 &&
        firstListener->stops == 1 && secondListener->stops == 1, "Unbalanced component lifecycle");
    simulation.update(step);
    check(firstListener->updates == 2 && firstListener->steps == 2 && firstListener->completedSteps == 2,
        "Stopped simulation delivered frame or physics callbacks");
    secondListener->failStart = true;
    rejects([&]
    {
        simulation.start(scene);
    });
    check(!scene->isSimulating() && firstListener->stops == 2 && secondListener->stops == 2,
        "Failed startup did not unwind both listeners");
    secondListener->failStart = false;
    simulation.start(scene);
    check(simulation.releaseIfNeeded() && !simulation.captureSuspended() &&
        simulation.restoreCapture() && !simulation.mouseInputCaptured(), "An uncaptured session acquired the cursor");
    simulation.stop();
}

void visitorSession()
{
    using Controller = bg2e::scene::CharacterControllerComponent;
    using Input = bg2e::scene::FirstPersonControllerComponent;
    Fixture fixture;
    auto root = childOf(*fixture.root, "Visitor", {0, 2, 0});
    auto controller = std::make_shared<Controller>();
    auto input = std::make_shared<Input>();
    input->setSettings({3, 1, 80, Input::JumpKey::J});
    root->addComponent(controller);
    root->addComponent(input);
    rejects([&] { controller->configuration(); });
    check(!input->eyes(), "Camera-less player unexpectedly acquired a view");
    auto piece = childOf(*root, "Capsule", {0, 0.9f, 0});
    auto collider = std::make_shared<Collider>();
    piece->addComponent(collider);
    rejects([&] { controller->configuration(); });
    Collider::Settings capsule;
    capsule.kind = Collider::Kind::Capsule;
    capsule.height = 1.8f;
    capsule.radius = 0.3f;
    collider->setSettings(capsule);
    auto eyes = childOf(*root, "Eyes", {0, 1.6f, 0});
    eyes->addComponent(new bg2e::scene::CameraComponent());
    eyes->camera()->setProjection(new bg2e::math::PerspectiveProjection());
    auto other = childOf(*fixture.root, "Other", {5, 0, 0});
    other->addComponent(new Domain());
    other->transform()->setMatrix(glm::rotate(other->transform()->matrix(), glm::radians(90.0f), glm::vec3(0, 1, 0)));
    auto destinationFloor = childOf(*other, "Landing", {0, -0.5f, 0});
    destinationFloor->addComponent(new Collider());
    check(bg2e_composer::command::supportedComponent(*controller) &&
        bg2e_composer::command::supportedComponent(*input) &&
        bg2e::reflection::TypeRegistry::get().type(input->typeName()) &&
        bg2e::reflection::TypeRegistry::get().type(controller->typeName()), "Visitor authoring adapter missing");
    using namespace bg2e::json;
    auto data = JSON(JsonObject{{"scene", JSON(JsonList{fixture.root->serializeReferences({})})}});
    auto scene = bg2e::scene::Scene::deserialize(JsonParser(data->serialize()).parse(), {});
    auto loaded = scene->rootNode()->children().at(0)->children().at(0);
    check(loaded->getComponent<Controller>() && loaded->getComponent<Input>() &&
        loaded->getComponent<Input>()->settings().jumpKey == Input::JumpKey::J &&
        loaded->getComponent<Controller>()->configuration().capsule.height == 1.8f, "Lost visitor settings");
    // Drive the same character without a player, Composer or input events.
    loaded->removeComponent(loaded->getComponent<Input>()->shared_from_this());
    auto* npc = loaded->getComponent<Controller>();
    SimulationDelegate standalone;
    for (int pass = 0; pass < 2; ++pass)
    {
        standalone.start(scene);
        check(!scene->activePlayer(), "Standalone NPC unexpectedly selected a player");
        const auto dt = standalone.world(0).stepSeconds();
        const auto x = loaded->worldPosition().x;
        npc->setDesiredVelocity({1, 0});
        standalone.update(4 * dt);
        const auto moved = loaded->worldPosition().x;
        npc->stop();
        standalone.update(dt);
        check(moved > x && std::abs(loaded->worldPosition().x - moved) < 1e-4f,
            "NPC locomotion required a player or ignored stop");
        standalone.stop();
        check(!scene->isSimulating(), "Standalone stop left the scene running");
    }
    {
        bg2e_composer::SimulationSession session(fixture.root);
        auto* visitor = session.visitor();
        auto* camera = session.preview->scene()->mainCamera()->ownerNode();
        check(visitor && visitor != root.get() && session.preview->camera() && camera->parent() == visitor, "Visitor camera not isolated");
        const auto dt = session.world(0).stepSeconds();
        visitor->getComponent<Input>()->applyInput({1, -1}, {90, -120}, false);
        check(camera->transform()->matrix()[1].z > 0.98f && visitor->transform()->matrix()[2].x < -0.99f,
            "Look did not apply before the first tick");
        session.advance(4 * dt);
        const auto before = visitor->worldPosition();
        check(std::abs(before.x - 0.14142f) < 0.005f && std::abs(before.z - 0.14142f) < 0.005f &&
            before.y < 2 && visitor->transform()->matrix()[2].x < -0.99f, "Diagonal speed or look sampling failed");
        visitor->getComponent<Controller>()->stop();
        session.transfer(*visitor, 1);
        check(glm::distance(before, visitor->worldPosition()) < 1e-4f, "Visitor transfer changed position");
        session.advance(dt);
        check(visitor->worldPosition().y < before.y - 0.01f &&
            std::abs(visitor->worldPosition().x - before.x) < 1e-4f, "Transfer lost falling velocity or retained input");
        session.teleportVisitor({0, 3, 0});
        check(visitor->transform()->translation().y == 3, "Visitor teleport failed");
        session.teleportVisitor({0, 0, 0});
        visitor->getComponent<Input>()->applyInput({0, 0}, {0, 0}, true);
        session.advance(0);
        visitor->getComponent<Input>()->applyInput({0, 0}, {0, 0}, false);
        session.advance(4 * dt);
        check(visitor->transform()->translation().y > 0.2f, "Jump edge lost before the next domain tick");
    }
    check(fixture.scene.mainCamera() == fixture.root->camera() && root->transform()->translation().y == 2 &&
        eyes->transform()->matrix()[1].z == 0, "Preview modified authored camera or feet");
    root->addComponent(new RigidBody());
    rejects([&] { controller->configuration(); });
}

void movingPlatform()
{
    Fixture fixture;
    auto platform = childOf(*fixture.root, "Platform");
    auto driver = std::make_shared<RigidBody>();
    RigidBody::Settings motion;
    motion.mode = RigidBody::Mode::Kinematic;
    motion.friction = 1;
    driver->setSettings(motion);
    platform->addComponent(driver);
    auto surface = std::make_shared<Collider>();
    Collider::Settings dimensions;
    dimensions.size = {4, 0.5f, 3};
    surface->setSettings(dimensions);
    platform->addComponent(surface);
    auto rider = movingBox(*fixture.root, "Rider", glm::vec3(0));
    rider->transform()->setTranslation(0, 0.76f, 0);
    bg2e_composer::SimulationSession session(fixture.root);
    auto* copy = session.rigidOwners()[0];
    auto& world = session.world(0);
    const auto handle = session.body(*copy);
    session.drivePlatform(*copy);
    for (int tick = 0; tick < 180; ++tick)
    {
        session.advance(world.stepSeconds());
        if (tick == 59)
        {
            const auto midway = world.state(handle);
            check(std::abs(midway.pose.position.x - 1) < 1e-4 && midway.linearVelocity.x > 1.4f,
                "Platform missed its mid-travel target or velocity");
        }
    }
    const auto final = world.state(handle);
    const auto carried = world.state(session.body(*session.rigidOwners()[1]));
    check(std::abs(final.pose.position.x - 2) < 1e-4 && glm::length(final.linearVelocity) < 1e-4f &&
        std::abs(carried.pose.position.x - 2) < 0.15 && std::abs(carried.pose.position.y - 0.75) < 0.05 &&
        platform->transform()->translation().x == 0, "Rider slipped, platform failed to stop or authored pose changed");
}

void builderCollision(const Runtime& runtime)
{
    using Builder = bg2e::scene::GeometryBuilderComponent;
    using Destination = Builder::Destination;
    using Collision = Builder::Collision;
    using namespace bg2e::geobuild;
    using namespace bg2e_composer::workspaces::volume;

    Fixture fixture;
    auto node = childOf(*fixture.root, "CPU volume");
    auto builder = std::make_shared<Builder>();
    node->addComponent(builder);
    Recipe recipe;
    check(recipe.add({.label = "Cube"}).has_value(), "Could not create volume operand");
    const auto bake = [](const Recipe& input)
    {
        auto geometry = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(input));
        return bakeSurfaceVertices(extractLogicalRegions(geometry), glm::mat4(1));
    };
    auto surface = bake(recipe);
    SurfaceGroups groups(surface.revision);
    auto legacy = builder->serializeReferences({});
    legacy->objectValue().erase("destination");
    legacy->objectValue().erase("collision");
    legacy->objectValue().erase("emptyOutput");
    Builder previous;
    previous.deserialize(legacy, {});
    check(previous.destination() == Destination::Drawable && previous.recipeDiagnostic().empty(), "Legacy output changed");
    check(builder->publish(recipe, surface, groups, Destination::Collider, Collision::TriangleMesh).ok(),
        "CPU-only publication required a graphics device");
    const auto* collider = builder->colliderOutput();
    check(collider && !node->drawableRender() && !builder->outputOwner() && collider->bakedSurface() &&
        collider->buildPart(runtime).shape->staticOnly(), "CPU collider did not use its baked surface");
    const auto baked = collider->bakedSurface();
    check(groups.createGroup("Visual only").has_value() &&
        builder->publish(recipe, surface, groups, Destination::Collider, Collision::TriangleMesh).ok() &&
        builder->colliderOutput() == collider && collider->bakedSurface() == baked,
        "Visual grouping replaced immutable collision geometry");
    auto invalid = surface;
    invalid.indices[0] = invalid.vertices.size();
    check(!builder->publish(recipe, invalid, groups, Destination::Collider, Collision::ConvexHull).ok() &&
        !builder->publish(recipe, surface, groups, Destination::Both, Collision::ConvexHull).ok() &&
        builder->colliderOutput() == collider && builder->collision() == Collision::TriangleMesh &&
        builder->destination() == Destination::Collider, "Failed dual publication changed collision state");

    node->addComponent(new RigidBody());
    check(!builder->publish(recipe, surface, groups, Destination::Collider, Collision::TriangleMesh).ok(),
        "Moving triangle output was accepted");
    check(builder->publish(recipe, surface, groups, Destination::Collider, Collision::ConvexHull).ok() &&
        builder->colliderOutput()->bakedSurface() == baked &&
        !builder->colliderOutput()->buildPart(runtime).shape->staticOnly(), "Hull did not reuse the CPU input");
    auto copy = node->clone();
    check(copy->getComponent<Builder>()->colliderOutput() != builder->colliderOutput() &&
        copy->getComponent<Collider>()->bakedSurface() == baked, "Clone lost immutable collision data");

    const auto data = fixture.root->serializeReferences({});
    Node loaded;
    loaded.deserialize(bg2e::json::JsonParser(data->serialize()).parse(), {});
    auto* restored = loaded.children().at(0)->getComponent<Builder>();
    check(restored && restored->destination() == Destination::Collider && !restored->outputOwner() &&
        restored->colliderOutput() && restored->colliderOutput()->bakedSurface()->vertices == baked->vertices &&
        restored->colliderOutput()->bakedSurface()->triangles == baked->triangles &&
        !restored->colliderOutput()->buildPart(runtime).shape->staticOnly(), "Collision round trip failed");
    bg2e_composer::SimulationSession preview(fixture.root);
    preview.advance(preview.world(0).stepSeconds());
    check(preview.world(0).contains(preview.body(*preview.rigidOwners().at(0))),
        "Collider-only volume failed to simulate");

    auto unrelated = std::make_shared<bg2e::scene::DrawableComponent>();
    node->addComponent(unrelated);
    Recipe empty;
    const auto blank = bake(empty);
    SurfaceGroups blankGroups(blank.revision);
    check(builder->publish(empty, blank, blankGroups, Destination::Collider, Collision::ConvexHull).ok() &&
        !node->getComponent<Collider>() && node->getComponent<RigidBody>() && node->drawable() == unrelated.get() &&
        !builder->outputOwner(), "Empty volume removed unrelated components");
    auto manual = std::make_shared<Collider>();
    node->addComponent(manual);
    check(!builder->publish(recipe, surface, groups, Destination::Collider, Collision::ConvexHull).ok() &&
        node->getComponent<Collider>() == manual.get() && !manual->bakedSurface(), "Builder stole a manual collider");

    DraftHistory history(Draft{});
    Draft dual;
    dual.destination = Destination::Both;
    dual.collision = Collision::ConvexHull;
    history.record(dual);
    check(history.step(false) && history.current().destination == Destination::Drawable &&
        history.step(true) && history.current().destination == Destination::Both &&
        history.current().collision == Collision::ConvexHull, "Draft replay lost destination or representation");
}

void colliderOutlines()
{
    namespace outline = bg2e::manipulation::detail;
    bg2e::manipulation::GizmoAndSelectionRenderer renderer;
    const auto selection = renderer.getOutlineColor();
    check(renderer.getColliderThickness() == 1 && renderer.getColliderColor() == glm::vec4(0, 1, 1, 1),
        "Unexpected collider defaults");
    renderer.setColliderThickness(0);
    check(renderer.getColliderThickness() == 1, "Collider width underflow");
    renderer.setColliderThickness(9);
    const glm::vec4 color(1, 0, 0, 0.3f);
    renderer.setColliderColor(color);
    check(renderer.getColliderThickness() == 8 && renderer.getColliderColor() == color &&
        renderer.getOutlineThickness() == 1 && renderer.getOutlineColor() == selection,
        "Collider appearance leaked into selection");

    Collider::Settings settings;
    settings.size = {4, 2, 1};
    settings.radius = 1;
    settings.height = 5;
    for (auto kind : {Collider::Kind::Box, Collider::Kind::Sphere, Collider::Kind::Cylinder, Collider::Kind::Capsule})
    {
        settings.kind = kind;
        glm::vec3 extent(0);
        int count = 0;
        outline::colliderEdges(settings, {}, [&](glm::vec3 a, glm::vec3 b)
        {
            extent = glm::max(extent, glm::max(glm::abs(a), glm::abs(b)));
            ++count;
        });
        const auto expected = kind == Collider::Kind::Box ? settings.size * 0.5f :
            (kind == Collider::Kind::Sphere ? glm::vec3(1) : glm::vec3(1, 2.5f, 1));
        check(glm::length(extent - expected) < 1e-5f && (kind == Collider::Kind::Box ? count == 12 : count > 64),
            "Wrong primitive outline dimensions");
    }

    bg2e::draw::Drawable::Mesh mesh;
    mesh.vertices.resize(4);
    mesh.vertices[0].position = {0, 0, 0};
    mesh.vertices[1].position = {4, 0, 0};
    mesh.vertices[2].position = {0, 1, 1};
    mesh.vertices[3].position = {100, 100, 100};
    mesh.indices = {0, 1, 2};
    mesh.submeshes.push_back({0, 3});
    const auto bounds = outline::localBounds(mesh, {glm::translate(glm::mat4(1), glm::vec3(1, 0, 0))});
    check(bounds.low == glm::vec3(1, 0, 0) && bounds.high == glm::vec3(5, 1, 1),
        "Collider bounds lost submesh transform or included unused vertices");
    settings.rotation.z = 45;
    settings.offset.x = 2;
    const auto world = glm::scale(glm::mat4(1), glm::vec3(2)) * bg2e::scene::detail::colliderTransform(settings);
    for (auto kind : {Collider::Kind::ConvexHull, Collider::Kind::TriangleMesh})
    {
        settings.kind = kind;
        int count = 0;
        outline::colliderEdges(settings, bounds, [&](glm::vec3 a, glm::vec3 b)
        {
            const glm::vec3 start(world * glm::vec4(a, 1));
            const glm::vec3 delta(world * glm::vec4(b - a, 0));
            if (count++ == 0)
            {
                check(std::abs(delta.x - delta.y) < 1e-5f && std::abs(glm::length(delta) - 8) < 1e-5f &&
                    std::abs(start.x - start.y - 4) < 1e-5f, "Local collider frame or scale lost");
            }
        });
        check(count == 12, "Mesh collider needs twelve oriented edges");
    }

    std::vector<bg2e::draw::pipeline::OverlayStroke> strokes;
    for (auto extent : {glm::vec2(1920, 1080), glm::vec2(540, 960)})
    {
        for (auto zoom : {0.25f, 1.0f})
        {
            for (int pixels : {1, 4, 8})
            {
                outline::appendStroke(strokes, {0, 0, 0.5f, 1}, {zoom, zoom, 0.5f, 1}, extent, pixels);
                check(!strokes.empty(), "Visible stroke was clipped");
                const auto width = glm::length(glm::vec2(strokes.back().offset) * extent);
                check(std::abs(width - pixels) < 1e-4f, "Stroke width depends on zoom or aspect ratio");
                strokes.clear();
            }
        }
    }
    outline::appendStroke(strokes, {0, 0, -1, 1}, {1, 0, -1, 1}, {800, 600}, 1);
    check(strokes.empty(), "Stroke behind near plane was drawn");
    outline::appendStroke(strokes, {0, 0, -1, 1}, {1, 0, 1, 1}, {800, 600}, 1);
    check(strokes.size() == 1 && std::abs(strokes.front().endpoints.x - 0.5f) < 0.002f,
        "Crossing stroke was not clipped at the near plane");
}

void meshAndScale(const Runtime& runtime)
{
    Fixture fixture;
    auto node = childOf(*fixture.root, "Collision mesh");
    auto collider = std::make_shared<Collider>();
    node->addComponent(collider);
    Collider::Settings settings;
    settings.kind = Collider::Kind::Cylinder;
    settings.rotation = {0, 90, 0};
    collider->setSettings(settings);
    node->transform()->setScale(2, 3, 2);
    auto cylinder = collider->buildPart(runtime);
    const auto& shape = std::get<Cylinder>(cylinder.shape->geometry());
    check(std::abs(shape.radius - 1) < 1e-5f && shape.height == 6, "Cylinder scale failed");
    settings.kind = Collider::Kind::Capsule;
    collider->setSettings(settings);
    rejects([&]
    {
        collider->buildPart(runtime);
    });
    node->transform()->setScale(2);
    check(std::get<Capsule>(collider->buildPart(runtime).shape->geometry()).height == 4,
        "Capsule height does not include both caps");

    auto drawable = std::make_shared<bg2e::draw::Drawable>();
    auto mesh = std::make_shared<bg2e::draw::Drawable::Mesh>();
    mesh->vertices.resize(4);
    mesh->vertices[0].position = {0, 0, 0};
    mesh->vertices[1].position = {1, 0, 0};
    mesh->vertices[2].position = {0, 1, 0};
    mesh->vertices[3].position = {0, 0, 1};
    mesh->indices = {0, 2, 1, 0, 1, 3, 0, 3, 2, 1, 2, 3};
    drawable->setMesh(mesh);
    node->addComponent(new bg2e::scene::DrawableComponent(drawable));
    auto shear = glm::mat4(1);
    shear[1][0] = 0.5f;
    node->transform()->setMatrix(shear);
    settings.rotation = glm::vec3(0);
    settings.kind = Collider::Kind::Box;
    collider->setSettings(settings);
    rejects([&]
    {
        collider->buildPart(runtime);
    });
    settings.kind = Collider::Kind::ConvexHull;
    collider->setSettings(settings);
    auto hull = collider->buildPart(runtime);
    check(std::get<ConvexHull>(hull.shape->geometry()).points.at(1).x == 0.5f &&
        mesh->vertices[2].position.x == 0, "Hull deformation modified source geometry");
    settings.kind = Collider::Kind::TriangleMesh;
    collider->setSettings(settings);
    check(collider->buildPart(runtime).shape->staticOnly(), "Static mesh construction failed");
    auto degenerate = std::make_shared<bg2e::draw::Drawable::Mesh>(*mesh);
    degenerate->vertices[1].position = degenerate->vertices[0].position;
    drawable->setMesh(degenerate);
    rejects([&]
    {
        collider->buildPart(runtime);
    });
    drawable->setMesh(mesh);
    node->transform()->setIdentity();
    node->addComponent(new RigidBody());
    check(!validateNodeComponents(*node).empty(), "Moving triangle mesh was not diagnosed");
    rejects([&]
    {
        collider->buildPart(runtime);
    });
}

}

int main()
{
    try
    {
        bg2e::physics::Runtime runtime;
        fallingBody(runtime);
        continuousCollision(runtime);
        shapes(runtime);
        lifetime(runtime);
        domainSession(true);
        domainSession(false);
        domainCoordinates();
        ownershipAndPersistence();
        sceneMotion();
        descendantRigidBodies();
        meshAndScale(runtime);
        builderCollision(runtime);
        colliderOutlines();
        domainScheduling();
        domainFrequencies();
        domainTransfer();
        movingPlatform();
        locomotion(runtime);
        characterPlatform(runtime);
        collisionSession();
        triggerSession();
        interactionSession();
        cameraAndPlayerSession();
        visitorSession();
        std::cout << "Physics probe passed with " << (runtime.usesDoublePositions() ? "double" : "float")
                  << " positions\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
