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

#include <ClickLauncher.hpp>
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/app/OffscreenApplication.hpp>
#include <bg2e/physics/SimulationDelegate.hpp>
#include <bg2e/db/LibraryPrefab.hpp>
#include <bg2e/db/LibraryResourceManager.hpp>
#include <bg2e/db/detail/EditableScene.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/db/scene_bg2.hpp>
#include <bg2e/plugin/PluginManager.hpp>
#include <bg2e/reflection/Registry.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/detail/ProjectSceneHost.hpp>
#include <bg2e/scene/TransformComponent.hpp>

#include <any>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using namespace bg2e;

void require(bool condition, const std::string& message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

void checkMotion(scene::Node& node, int64_t axis)
{
    auto* metadata = reflection::TypeRegistry::get().type("AxisRotateComponent");
    require(metadata && metadata->property("axis") && metadata->property("axis")->metadata.enumOptions.size() == 3,
        "Expected three reflected axis options");
    for (const auto& component : node.orderedComponents())
    {
        if (component->typeName() != "AxisRotateComponent")
        {
            continue;
        }
        auto* object = component.get();
        require(std::any_cast<int64_t>(metadata->property("axis")->getter(object)) == axis, "Axis changed");
        const auto settings = component->serializeReferences({})->serialize();
        const auto original = node.transform()->matrix();
        const auto number = [&](const char* key)
        {
            const auto* field = metadata->property(key);
            require(field && field->setter, std::string("Missing reflected setting ") + key);
            return std::any_cast<float>(field->getter(object));
        };
        auto copy = component->clone();
        require(copy && copy->serializeReferences({})->serialize() == settings, "Clone lost axis settings");
        const auto newAxis = (axis + 1) % 3;
        metadata->property("axis")->setter(copy.get(), newAxis);
        for (const auto* key : {"angularSpeed", "amplitude", "frequency"})
        {
            const float value = number(key) + 2.0f;
            metadata->property(key)->setter(copy.get(), value);
            require(std::any_cast<float>(metadata->property(key)->getter(copy.get())) == value,
                "Reflected edit was lost");
        }
        require(std::any_cast<int64_t>(metadata->property("axis")->getter(copy.get())) == newAxis &&
            copy->serializeReferences({})->serialize() != settings, "Reflected axis edit was lost");
        const float delta = 0.25f / number("frequency");
        glm::vec3 direction(0);
        direction[static_cast<int>(axis)] = 1;
        const auto rotation = glm::rotate(glm::mat4(1), glm::radians(number("angularSpeed") * delta), direction);
        component->simulationStarted();
        component->simulationUpdate(delta);
        const auto pose = node.transform()->matrix();
        require(glm::length(pose[3] - original[3] - glm::vec4(direction * number("amplitude"), 0)) < 0.0001f,
            "Unexpected quarter-cycle translation");
        for (int i = 0; i < 3; ++i)
        {
            require(glm::length(pose[i] - rotation * original[i]) < 0.0001f, "Unexpected rotation");
        }
        component->simulationStopped();
        require(node.transform()->matrix() == original && settings == component->serializeReferences({})->serialize(),
            "Playback changed the authored pose or settings");
        return;
    }
    throw std::runtime_error("Missing AxisRotateComponent on " + node.name());
}

void checkAssembly(scene::Node& root)
{
    require(root.children().size() == 2, "Expected two children");
    auto& sphere = *root.children()[0];
    auto& cylinder = *root.children()[1];
    const auto check = [](scene::Node& node, const std::string& id, int64_t axis)
    {
        require(node.transform() && !node.drawable() && node.drawableInstance() &&
            node.drawableInstance()->libraryReference() == "@library/primitives/" + id,
            "Missing linked instance for " + id);
        checkMotion(node, axis);
    };
    check(root, "cube", 1);
    check(sphere, "sphere", 0);
    check(cylinder, "cylinder", 2);
}

class Host final : public app::MainLoop {
  public:
    using MainLoop::MainLoop;
    using MainLoop::executeSafeUpdateScene;
};

void checkLauncher(draw::Engine& engine)
{
    auto world = std::make_shared<scene::Scene>();
    auto root = std::make_shared<scene::Node>("Domain");
    root->setDrawableCacheContext(engine.createDrawableCache());
    root->addComponent(new scene::PhysicsDomainComponent());
    auto camera = std::make_shared<scene::Node>("Camera");
    camera->addComponent(new scene::TransformComponent());
    camera->addComponent(new scene::CameraComponent());
    camera->camera()->setProjection(new math::PerspectiveProjection());
    auto muzzle = std::make_shared<scene::Node>("Muzzle");
    muzzle->addComponent(scene::TransformComponent::makeTranslated(0, -0.25f, -0.8f));
    auto launcher = std::make_shared<workshop::ClickLauncher>();
    muzzle->addComponent(launcher);
    camera->addChild(muzzle);
    root->addChild(camera);
    world->setSceneRoot(root);
    world->setMainCamera(camera->camera());
    {
        Host standalone("bg2e.tests.spawn");
        require(world->openProjectScene("Other") == scene::SceneOpenResult::NotSupported,
            "Standalone allowed project scene switching");
        require(!root->spawnFromLibrary("primitives/sphere"), "Standalone spawn succeeded");
        standalone.executeSafeUpdateScene();
        require(root->children().size() == 1, "Standalone changed the graph");
    }
    Host loop("bg2e.tests.spawn", app::ApplicationMode::PackagedPlayer);
    require(!root->spawnFromLibrary("missing") && !root->spawnFromLibrary("primitives"),
        "Accepted an unknown path or a group");
    const auto catalog = loop.librarySnapshot()->read();
    const auto* sphere = catalog.library.findByIdPath("primitives/sphere");
    require(sphere && catalog.library.idPath(*sphere) == "primitives/sphere", "Sphere path unavailable");
    const auto type = workshop::clickLauncherType();
    require(type.property("projectile") && type.property("lifetime") && type.property("axis") &&
        type.property("axis")->metadata.enumOptions.size() == 6, "Incomplete launcher inspector");
    launcher->setProjectile("");
    type.property("projectile")->setter(launcher.get(), catalog.library.idPath(*sphere));
    require(launcher->lifetime() == 2.0f, "Wrong default lifetime");
    launcher->mouseButtonDown(0, 0, 0);
    loop.executeSafeUpdateScene();
    require(root->children().size() == 1, "Editing fired a projectile");

    physics::SimulationDelegate simulation;
    using Result = scene::SceneOpenResult;
    require(world->openProjectScene("Other") == Result::NotActive, "Idle scene allowed switching");
    simulation.start(world);
    require(world->openProjectScene("Other") == Result::NotActive, "Unbound scene accepted a request");
    unsigned requests = 0;
    scene::detail::ProjectSceneHost::bind(*world, [&requests](const std::string&)
    {
        ++requests;
        return Result::Accepted;
    });
    require(world->openProjectScene("../Other") == Result::InvalidName &&
        world->openProjectScene("") == Result::InvalidName && requests == 0, "Invalid name reached the host");
    require(world->openProjectScene("Other") == Result::Accepted && requests == 1, "Player callback was skipped");
    simulation.mouseButtonDown(1, 0, 0);
    simulation.mouseButtonDown(0, 0, 0);
    type.property("axis")->setter(launcher.get(), static_cast<int64_t>(workshop::ClickLauncher::Axis::PlusX));
    type.property("lifetime")->setter(launcher.get(), 0.25f);
    simulation.mouseButtonDown(0, 0, 0);
    simulation.mouseButtonDown(0, 0, 0);
    camera->transform()->setTranslation(2, 0, 0);
    require(root->children().size() == 1, "Input mutated the scene during traversal");
    loop.executeSafeUpdateScene();
    require(root->children().size() == 4, "Expected one projectile per left press");
    const auto first = root->children()[1];
    const auto second = root->children()[2];
    require(first->drawableInstance() && second->drawableInstance() && first != second &&
        first->drawableInstance()->libraryReference() == "@library/primitives/sphere" &&
        first->drawableInstance()->geometry() == second->drawableInstance()->geometry(),
        "Shots must keep separate nodes and share the linked sphere geometry");
    require(first->transform()->translation() == glm::vec3(0, -0.25f, -0.8f) &&
        first->rigidBody() && second->rigidBody() &&
        first->rigidBody()->settings().linearVelocity == glm::vec3(0, 0, -50) &&
        second->rigidBody()->settings().linearVelocity == glm::vec3(50, 0, 0),
        "The click pose or launch axis changed before attachment");
    require(first->rigidBody()->settings().motionQuality == physics::MotionQuality::Discrete,
        "The initial tunneling exercise must use discrete collision detection");
    for (int i = 1; i <= 16; ++i)
    {
        simulation.update(0.125f);
        loop.executeSafeUpdateScene();
        require(root->children().size() == (i < 2 ? 4 : i < 16 ? 2 : 1), "Incorrect per-shot lifetime");
    }
    camera->transform()->setRotation(glm::radians(90.0f), 0, 1, 0);
    launcher->setAxis(workshop::ClickLauncher::Axis::MinusZ);
    launcher->setProjectile("primitives/cube");
    auto restored = std::make_shared<workshop::ClickLauncher>();
    restored->deserialize(launcher->serializeReferences({}), {});
    require(restored->axis() == launcher->axis() && restored->projectile() == "primitives/cube" &&
        restored->lifetime() == 0.25f, "Saved launcher settings changed");
    launcher->setProjectile("primitives/sphere");
    simulation.mouseButtonDown(0, 0, 0);
    loop.executeSafeUpdateScene();
    require(root->children().size() == 2 &&
        glm::length(root->children().back()->rigidBody()->settings().linearVelocity - glm::vec3(-50, 0, 0)) < 0.0001f,
        "Rotating the camera did not redirect the next shot");
    simulation.update(0.25f);
    loop.executeSafeUpdateScene();
    simulation.mouseButtonDown(0, 0, 0);
    simulation.stop();
    require(world->openProjectScene("Other") == Result::NotActive && requests == 1,
        "A stopped scene could still switch scenes");
    loop.executeSafeUpdateScene();
    require(root->children().size() == 1, "A stale shot survived simulation stop");

    bool attached = false;
    require(root->spawnFromLibrary("axis-demo", {}, [&](scene::Node* node)
    {
        attached = node->parent() == root.get() && node->children().size() == 2;
    }), "Prefab request rejected");
    loop.executeSafeUpdateScene();
    require(attached, "Prefab completion did not follow attachment");
}

void exercise(draw::Engine& engine, const fs::path& catalog, const fs::path& scenes)
{
    const auto snapshot = db::LibrarySnapshot::open(catalog);
    db::LibraryResolver resolver(snapshot);
    const auto analysis = db::LibraryResourceManager::analyzeShared(catalog);
    require(!analysis.cleanupBlocked && analysis.missingResources.empty() && analysis.unusedFiles.empty(),
        "The starter catalog has unverified dependencies");
    auto cache = engine.createDrawableCache();
    auto root = std::make_shared<scene::Node>("Primitives");
    root->setDrawableCacheContext(cache);
    for (const std::string shape : {"cube", "sphere", "plane", "cone", "cylinder"})
    {
        const auto id = "primitives/" + shape;
        const auto path = resolver.modelFile(id);
        const std::unique_ptr<db::Bg2Mesh> mesh(db::loadMeshBg2(path));
        require(mesh && mesh->mesh && !mesh->mesh->vertices.empty(), "Empty primitive " + shape);
        glm::vec3 low(1), high(-1);
        for (const auto& vertex : mesh->mesh->vertices)
        {
            low = glm::min(low, glm::vec3(vertex.position));
            high = glm::max(high, glm::vec3(vertex.position));
        }
        const glm::vec3 half(0.5f, shape == "plane" ? 0.0f : 0.5f, 0.5f);
        require(glm::length(low + half) < 0.0001f && glm::length(high - half) < 0.0001f,
            "Wrong primitive bounds for " + shape);
        auto node = db::instantiateLibraryBg2(resolver, id, path, *mesh, *cache);
        require(!node->drawable() && node->drawableInstance() && node->drawableInstance()->resourcesLoaded(),
            "Model insertion lost its instance");
        root->addChild(node);
    }
    auto assembly = db::LibraryPrefab::instantiate(resolver, "axis-demo", cache);
    checkAssembly(*assembly);
    require(assembly->drawableInstance()->geometry() == root->children()[0]->drawableInstance()->geometry(),
        "The prefab duplicated geometry");
    root->addChild(assembly);
    db::SceneSaveReport report;
    const auto file = scenes / "first/first.json";
    require(db::detail::saveEditableScene(root.get(), engine, file, report, snapshot), "Cannot save primitives");
    const auto saved = db::readSceneDocument(file)->serialize();
    require(db::detail::saveEditableScene(root.get(), engine, file, report, snapshot) &&
        db::readSceneDocument(file)->serialize() == saved, "A repeated save changed the scene");
    require(db::saveSceneReferences(assembly.get(), scenes / "references/references.json"),
        "Cannot save prefab references");
    for (const auto& entry : fs::recursive_directory_iterator(file.parent_path()))
    {
        require(!entry.is_regular_file() || entry.path() == file, "Scene copied a shared file");
    }
    auto other = db::LibraryPrefab::instantiate(resolver, "axis-demo", cache);
    require(db::detail::saveEditableScene(other.get(), engine, scenes / "second/second.json", report, snapshot),
        "Cannot save second scene");
    db::LibraryResourceManager::verifyPackage(catalog, scenes);
}

void reopen(const fs::path& content)
{
    const auto catalog = content / "library/library.json";
    db::LibraryResolver resolver(db::LibrarySnapshot::open(catalog));
    for (const std::string name : {"first", "second", "references"})
    {
        const auto file = content / "scene" / name / (name + ".json");
        auto loaded = scene::Scene::deserialize(db::readSceneDocument(file), file.parent_path(), resolver);
        auto* root = loaded->rootNode()->children().at(0).get();
        if (name == "first")
        {
            require(root->children().size() == 6, "Saved scene lost placements");
            for (size_t i = 0; i < 5; ++i)
            {
                auto* instance = root->children()[i]->drawableInstance();
                require(instance && instance->resourcePath() == resolver.modelFile(instance->libraryReference().substr(9)),
                    "Saved placement did not resolve against the moved catalog");
            }
            root = root->children().back().get();
        }
        checkAssembly(*root);
    }
}

class Probe final : public app::DrawOffscreenApplicationDelegate {
  public:
    explicit Probe(fs::path content) : _content(std::move(content))
    {
    }

    void initConfig(int, char**, app::DrawOffscreenApplicationConfig& config) override
    {
#ifdef __APPLE__
        config.engine.backend = gpu::BackendType::Metal;
#else
        config.engine.backend = gpu::BackendType::Vulkan;
#endif
        config.extent = {8, 8};
        config.createDepthImage = false;
    }

    void init(draw::Engine* engine, gpu::OffscreenSurface*) override
    {
        checkLauncher(*engine);
        exercise(*engine, _content / "library/library.json", _content / "scene");
    }

    void render(const draw::FrameContext&) override
    {
    }

    bool continueRendering() const override
    {
        return false;
    }

  private:
    fs::path _content;
};

}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 4, "Expected plugin, template library and scratch directory");
        const auto content = fs::path(argv[3]) / "content";
        fs::create_directories(content / "scene");
        fs::copy(argv[2], content / "library", fs::copy_options::recursive);
        auto& plugins = plugin::PluginManager::get();
        const auto plugin = plugins.loadPlugin(argv[1]);
        require(plugin.loaded(), plugin.message);
        {
            app::OffscreenApplication application;
            application.init(0, nullptr, "bg2e.sdk.library", std::make_shared<Probe>(content));
            require(application.run() == 0, "Offscreen verification failed");
        }
        const auto moved = content.parent_path() / "moved";
        fs::rename(content, moved);
        reopen(moved);
        const auto result = plugins.unload(plugin.handle, {.services = {.stopped = true}});
        require(result.status == bg2e::plugin::UnloadStatus::Unloaded, result.message);
        require(db::LibraryResourceManager::analyzeShared(moved / "library/library.json").cleanupBlocked,
            "The plugin's dependency declaration survived unload");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
