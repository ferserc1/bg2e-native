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

#include <StageScene.hpp>
#include <command/geometry/GeometryCommands.hpp>
#include <command/material/MaterialCommands.hpp>
#include <command/scene/ImportCommand.hpp>

#include <bg2e/app/OffscreenApplication.hpp>
#include <bg2e/db/LibraryEditSession.hpp>
#include <bg2e/db/library.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/db/LibraryPrefab.hpp>
#include <bg2e/db/detail/EditableScene.hpp>
#include <bg2e/db/scene_bg2.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/geo/cube.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
namespace fs = std::filesystem;
using namespace bg2e;
using namespace bg2e_composer;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

void applied(app::CommandResult result)
{
    if (result.status != app::CommandStatus::Applied)
    {
        throw std::runtime_error("Expected a published history command: " + std::string(result.message));
    }
}

void replayGeometry(const std::shared_ptr<StageScene>& stage, app::CommandHistory& history,
    const std::shared_ptr<scene::Node>& parent, const std::shared_ptr<scene::Node>& instance)
{
    using command::geometry::Operation;
    auto resource = parent->drawable()->drawable();
    auto child = std::make_shared<scene::Node>("Selected child");
    auto childResource = std::make_shared<draw::Drawable>();
    auto childMesh = std::shared_ptr<geo::Mesh>(geo::createCube(2, 2, 2));
    // Both submeshes use the same source vertices in different coordinate frames.
    childMesh->submeshes.assign(2, {0, static_cast<uint32_t>(childMesh->indices.size())});
    childResource->setMesh(childMesh);
    childResource->load(resource->engine());
    child->addComponent(new scene::DrawableComponent(childResource));
    child->addComponent(scene::TransformComponent::makeRotated(0.7f, 0, 0, 1));
    parent->addChild(child);
    auto leaf = std::make_shared<scene::Node>("Unselected leaf");
    child->addChild(leaf);
    const auto childFrame = glm::translate(glm::mat4(1), glm::vec3(3, 0, 1));
    childResource->setSubmeshTransform(childFrame);

    const bool hadTransform = parent->transform() != nullptr;
    auto parentTransform = parent->transform();
    if (!parentTransform)
    {
        parent->addComponent(new scene::TransformComponent());
        parentTransform = parent->transform();
    }
    const auto original = parentTransform->matrix();
    auto matrix = glm::scale(glm::mat4(1), glm::vec3(-2, 3, 1));
    matrix[1].x = 1;
    matrix[3] = glm::vec4(3, 4, 5, 1);
    parentTransform->setMatrix(matrix);
    const auto childLocal = child->transform()->matrix();
    const auto leafWorld = leaf->worldMatrix();
    const auto childPoint = [&](uint32_t sub)
    {
        const auto index = childMesh->indices.at(childMesh->submeshes.at(sub).firstIndex);
        return child->worldMatrix() * childResource->submeshTransform(sub) * glm::vec4(childMesh->vertices.at(index).position, 1);
    };
    const auto firstPoint = childPoint(0);
    const auto secondPoint = childPoint(1);
    const auto originalVertex = resource->mesh()->vertices.front().position;
    const auto count = history.undoCount();
    const std::vector<std::weak_ptr<scene::Node>> selected{child, instance, parent};
    for (auto operation : {Operation::ApplyTransform, Operation::ApplyScale})
    {
        applied(history.execute(std::make_unique<command::geometry::TransformGeometry>(stage, selected, operation)));
        const auto checkForward = [&]
        {
            require(history.undoCount() == count + 1 && leaf->transform(), "Missing compound geometry edit");
            require(glm::length(childPoint(0) - firstPoint) < 1e-4f && glm::length(childPoint(1) - secondPoint) < 1e-4f,
                "Baking moved vertices shared across different submesh frames");
            for (int col = 0; col < 4; ++col)
            {
                require(glm::length(leaf->worldMatrix()[col] - leafWorld[col]) < 1e-4f, "Baking moved a descendant");
            }
            if (operation == Operation::ApplyTransform)
            {
                require(parentTransform->matrix() == glm::mat4(1) && child->transform()->matrix() == glm::mat4(1),
                    "Selected transforms were not reset");
            }
            else
            {
                require(glm::length(parentTransform->scaleValue() - glm::vec3(1)) < 1e-5f &&
                    glm::length(child->transform()->scaleValue() - glm::vec3(1)) < 1e-5f &&
                    glm::determinant(glm::mat3(parentTransform->matrix())) < 0,
                    "Apply Scale did not preserve the reflection with unit axis lengths");
            }
            require(instance->drawableInstance()->geometry() == resource->mesh(),
                "The instance lost its shared geometry");
        };
        checkForward();
        applied(history.undo());
        require(!leaf->transform() && parentTransform->matrix() == matrix && child->transform()->matrix() == childLocal &&
            resource->mesh()->vertices.front().position == originalVertex, "Undo lost the initial geometry or transforms");
        applied(history.redo());
        checkForward();
        applied(history.undo());
    }
    parentTransform->setMatrix(original);
    parent->removeChild(child);
    if (!hadTransform)
    {
        parent->removeComponent(parentTransform->shared_from_this());
    }
}

void linkedPlacement(draw::Engine& engine, const fs::path& catalogPath, const fs::path& scratch)
{
    const auto snapshot = db::LibrarySnapshot::open(catalogPath);
    const db::LibraryResolver resolver(snapshot);
    const auto source = resolver.modelFile("plane");
    const auto mesh = std::unique_ptr<db::Bg2Mesh>(db::loadMeshBg2(source));
    auto cache = engine.createDrawableCache();
    auto root = std::make_shared<scene::Node>("Linked placements");
    root->setDrawableCacheContext(cache);
    auto first = db::instantiateLibraryBg2(resolver, "plane", source, *mesh, *cache);
    auto second = db::instantiateLibraryBg2(resolver, "plane", source, *mesh, *cache);
    root->addChild(first);
    root->addChild(second);
    auto* instance = first->drawableInstance();
    auto* sibling = second->drawableInstance();
    require(instance && sibling && !first->drawable() && instance->geometry() == sibling->geometry(),
        "First library placement became an owner or duplicated geometry");
    auto& material = instance->material();
    material.setRoughness(0.0f);
    material.albedoTexture()->setUseMipmaps(false);
    instance->setSubmeshVisibility(false);
    instance->setRayTracingEnabled(false);
    const auto transform = glm::translate(glm::mat4(1), glm::vec3(3, 0, 0));
    instance->setSubmeshTransform(transform);
    auto copy = std::dynamic_pointer_cast<scene::DrawableInstanceComponent>(instance->clone());
    require(copy && copy->libraryReference() == "@library/plane" && copy->libraryCatalogPath() == snapshot->path(),
        "Clone lost the authored model or source catalog");
    const auto folder = scratch / "linked-scene";
    const auto file = folder / "scene.json";
    db::SceneSaveReport report;
    require(db::detail::saveEditableScene(root.get(), engine, file, report, snapshot),
        "Linked scene could not be published");
    const auto bytes = db::readSceneDocument(file)->serialize();
    require(bytes.find("@library/plane") != std::string::npos && bytes.find("albedoTextureSettings") != std::string::npos &&
        bytes.find("\"albedoTexture\"") == std::string::npos && instance->resourcePath() == source &&
        cache->inspect(instance->resourceHandle())->publishedExports.empty(),
        "A sampler or scalar edit exported inherited dependencies");
    for (const auto& item : fs::directory_iterator(folder))
    {
        require(item.path() == file, "Linked-only scene staged extra resources");
    }
    const auto reload = [&](scene::DrawableInstanceComponent& component)
    {
        auto result = std::make_shared<scene::DrawableInstanceComponent>();
        result->deserializeModel(component.serializeReferences(folder), folder, resolver, "Reload");
        auto node = std::make_shared<scene::Node>("Reload");
        node->setDrawableCacheContext(cache);
        node->addComponent(result);
        result->loadResources(engine);
        require(result->resourcesLoaded(), "Library overlay did not reload");
        return node;
    };
    auto restored = reload(*instance);
    const auto& appearance = restored->drawableInstance()->effectiveMaterial(0);
    require(appearance.roughness() == 0 && !appearance.albedoTexture()->useMipmaps() &&
        appearance.albedoScale() == sibling->effectiveMaterial(0).albedoScale() &&
        appearance.albedoUVSet() == sibling->effectiveMaterial(0).albedoUVSet() &&
        !restored->drawableInstance()->submeshVisibility(0) &&
        restored->drawableInstance()->localSubmeshTransform(0) == transform,
        "Sparse overlay reset inherited controls or lost explicit values");
    instance->material().setAlbedoTexture(std::shared_ptr<base::Texture>{});
    require(!reload(*instance)->drawableInstance()->effectiveMaterial(0).albedoTexture() &&
        sibling->effectiveMaterial(0).albedoTexture(), "Texture removal leaked or was lost");

    const auto pending = instance->serializeReferences(folder);
    const auto hidden = source.parent_path() / "temporarily-unavailable.bg2";
    fs::rename(source, hidden);
    auto missing = std::make_shared<scene::DrawableInstanceComponent>();
    missing->deserializeModel(pending, folder, resolver, "Missing");
    fs::rename(hidden, source);
    auto retry = std::dynamic_pointer_cast<scene::DrawableInstanceComponent>(missing->clone());
    require(retry && retry->resourcePath().empty() && retry->serializeReferences(scratch)->serialize() == pending->serialize(),
        "A pending clone lost the link or overlay during Save As");
    auto retryNode = std::make_shared<scene::Node>("Retry");
    retryNode->setDrawableCacheContext(cache);
    retryNode->addComponent(retry);
    retry->retryResources();
    retry->loadResources(engine);
    require(retry->resourcesLoaded() && retry->resourcePath() == source && !retry->effectiveMaterial(0).albedoTexture(),
        "Retry failed to resolve the original catalog and replay the pending removal");

    auto replacement = instance->effectiveMaterial(0);
    require(resolver.materialModifier("white").apply(replacement), "Modifier failed to apply");
    instance->setMaterial(replacement);
    const auto modified = scratch / "modified-scene" / "scene.json";
    require(db::detail::saveEditableScene(root.get(), engine, modified, report, snapshot),
        "Replacement image could not be published");
    size_t images = 0;
    for (const auto& item : fs::directory_iterator(modified.parent_path()))
    {
        if (item.path().extension() == ".png")
        {
            ++images;
        }
    }
    const auto modifiedBytes = db::readSceneDocument(modified)->serialize();
    require(images == 1 && modifiedBytes.find("\"albedoTexture\"") != std::string::npos &&
        modifiedBytes.find("@library/white") == std::string::npos, "Replacement image or modifier provenance is incorrect");

    auto ordinary = std::make_shared<scene::DrawableInstanceComponent>();
    require(ordinary->setResource(*cache, instance->resourceHandle()).ok(), "Cannot bind a private instance");
    auto local = std::make_shared<scene::Node>("Private");
    local->addComponent(ordinary);
    root->addChild(local);
    const auto mixed = scratch / "mixed-scene" / "scene.json";
    require(db::detail::saveEditableScene(root.get(), engine, mixed, report, snapshot) &&
        ordinary->resourcePath().parent_path() == mixed.parent_path() && fs::is_regular_file(ordinary->resourcePath()) &&
        instance->resourcePath() == source && instance->libraryReference() == "@library/plane" &&
        reload(*instance)->drawableInstance()->localSubmeshTransform(0) == transform,
        "A private publication redirected the shared link or applied its basis twice");
    const auto standalone = scratch / "standalone-scene" / "scene.json";
    require(db::saveScene(root.get(), engine, standalone) &&
        db::readSceneDocument(standalone)->serialize().find("@library/") == std::string::npos &&
        instance->libraryReference().empty() && instance->resourcePath().parent_path() == standalone.parent_path(),
        "Explicit standalone consumption retained a catalog dependency");
}

void replay(draw::Engine& engine, const fs::path& fixture, const fs::path& scratch)
{
    auto dispatcher = std::make_shared<command::Dispatcher>(1, true,
        [](auto, auto*, auto run, auto) { run(); }, [](const auto&) {}, [](auto) {});
    auto stage = std::make_shared<StageScene>(&engine);
    stage->create(dispatcher);
    auto root = stage->document().root;
    auto selection = std::make_shared<manipulation::SelectionManager>(&engine);
    auto& history = dispatcher->history();

    const auto catalogPath = scratch / "replay.json";
    const auto resources = scratch / "replay";
    fs::create_directories(resources);
    const auto modelFile = resources / "Plane.bg2";
    const auto textureFile = resources / "white_texture.png";
    const auto modelTextureFile = resources / "model-texture.png";
    fs::copy_file(fixture / "white_texture.png", modelTextureFile);
    fs::copy_file(fixture / "white_texture.png", textureFile);
    auto mesh = std::unique_ptr<db::Bg2Mesh>(db::loadMeshBg2(fixture / "Plane.bg2"));
    mesh->materials.at(0).setAlbedoTexture(std::make_shared<base::Texture>(modelTextureFile));
    mesh->materials.at(0).albedoTexture()->setUseMipmaps(true);
    mesh->materials.at(0).setAlbedoScale(glm::vec2(2, 3));
    mesh->materials.at(0).setAlbedoUVSet(1);
    mesh->materials.at(0).setRoughness(0.7f);
    db::storeMeshBg2(modelFile, mesh.get());

    lib::Library catalog;
    auto model = std::make_unique<lib::ModelNode>();
    model->setId("plane");
    model->setFile(lib::ResourceReference(modelFile));
    catalog.root().append(std::move(model));
    auto material = std::make_unique<lib::MaterialNode>();
    material->setId("white");
    material->setMaterialModifier(utils::MaterialModifier(
        R"({"roughness":0.2,"albedoTexture":"white_texture.png"})", resources));
    catalog.root().append(std::move(material));
    db::saveLibrary(catalog, catalogPath);
    linkedPlacement(engine, catalogPath, scratch);

    auto loaded = db::loadLibrary(catalogPath);
    const auto& modelNode = static_cast<const lib::ModelNode&>(loaded.library.root().at(0));
    auto candidate = stage->prepareImport(modelNode.file().resolvedPath());
    stage->placeNewNode(*candidate, *root);
    auto drawableNode = candidate->children().front();
    auto* drawable = drawableNode->drawable();
    require(drawable && drawable->resourcesLoaded(), "Library model was not realized");
    const auto geometry = drawable->geometry();
    const auto modelImage = drawable->drawMaterial(0)->texture(draw::TextureSlot::Albedo)->imageResource();
    auto placement = std::make_unique<command::scene::EditNodes>(stage, selection,
        command::scene::NodeEdit::Insert, std::vector{candidate}, root, "Insert Library Model");
    auto validate = [modelFile] { return fs::is_regular_file(modelFile); };
    applied(history.execute(std::make_unique<command::scene::ApplyImport>(
        std::move(placement), nullptr, candidate, validate)));

    const auto exportDirectory = scratch / "staged-export";
    fs::create_directory(exportDirectory);
    const auto exported = exportDirectory / "model.bg2";
    require(stage->exportModels({drawableNode}, exported, false), "Scene drawable could not be staged for the catalog");
    const auto exportedCatalog = scratch / "exported.json";
    db::saveLibrary(lib::Library{}, exportedCatalog);
    db::LibraryEditSession edit(exportedCatalog);
    const auto plan = edit.planImport({{exported, "Exported plane"}});
    const auto imported = edit.importModels(std::nullopt, plan);
    const auto* entry = dynamic_cast<const lib::ModelNode*>(imported.added.at(0).get());
    require(entry && entry->name() == "Exported plane" && entry->id() == "EXPORTED_PLANE" &&
        entry->file().path() == fs::path("Exported plane") / "model.bg2" && history.undoCount() == 1,
        "Scene export did not create an independent, named catalog entry");
    const auto dependencies = db::meshTexturePaths(entry->file().resolvedPath());
    require(dependencies.size() == 1 && fs::is_regular_file(dependencies.front()) &&
        dependencies.front().parent_path() == entry->file().resolvedPath().parent_path(),
        "The exported model's texture was not copied into its library directory");

    applied(history.undo());
    require(!candidate->parent(), "Undo did not detach the imported branch");
    fs::remove(modelFile);
    fs::remove(modelTextureFile);
    applied(history.redo());
    require(candidate->parent() == root.get() && drawable->geometry() == geometry && drawable->resourcesLoaded() &&
        drawable->drawMaterial(0)->texture(draw::TextureSlot::Albedo)->imageResource() == modelImage,
        "Redo did not reuse the original realized model");

    // A new instance independently initializes its own authored materials.
    fs::copy_file(fixture / "white_texture.png", modelTextureFile);
    auto instanceNode = std::make_shared<scene::Node>("Instance");
    root->addChild(instanceNode);
    auto instance = std::make_shared<scene::DrawableInstanceComponent>();
    instanceNode->addComponent(instance);
    const auto handle = drawable->resourceHandle();
    require(handle.valid() && instance->setResource(*handle.context(), handle).ok(),
        "Could not create an instance of the imported geometry");
    auto initialInstance = instance->effectiveMaterial(0);
    initialInstance.setRoughness(0.65f);
    instance->setMaterial(initialInstance);
    instance->loadResources(engine);
    stage->prepareTools(instanceNode);
    const auto prefabFile = scratch / "prefabs.json";
    db::saveLibrary(lib::Library{}, prefabFile);
    db::LibraryEditSession prefabs(db::LibrarySnapshot::open(prefabFile));
    const auto priorPath = instance->resourcePath();
    const auto priorExports = handle.context()->inspect(handle)->publishedExports.size();
    const auto placementMatrix = glm::translate(glm::mat4(1), glm::vec3(3, 5, 1));
    instance->setSubmeshTransform(placementMatrix);
    db::LibraryPrefab::importSubtree(prefabs, std::nullopt, *instanceNode, engine, "Instance only");
    db::LibraryPrefab::importSubtree(prefabs, std::nullopt, *candidate, engine, "Owner branch");
    const db::LibraryResolver prefabCatalog(prefabs.snapshot());
    const auto& generated = dynamic_cast<const lib::GroupNode&>(prefabCatalog.node("drawables"));
    require(generated.children().size() == 1 && instance->resourcePath() == priorPath &&
        handle.context()->inspect(handle)->publishedExports.size() == priorExports &&
        instance->resourceHandle() == handle && drawable->resourceHandle() == handle,
        "Prefab capture duplicated geometry or changed document publication state");
    {
        auto prefabCache = engine.createDrawableCache();
        const auto first = db::LibraryPrefab::instantiate(prefabCatalog, "INSTANCE_ONLY", prefabCache);
        const auto second = db::LibraryPrefab::instantiate(prefabCatalog, "INSTANCE_ONLY", prefabCache);
        auto* a = first->drawableInstance();
        auto* b = second->drawableInstance();
        require(a && b && a->resourcesLoaded() && a->geometry() == b->geometry() &&
            a->drawMaterial(0) != b->drawMaterial(0) && a->localSubmeshTransform(0) == placementMatrix &&
            a->effectiveMaterial(0).roughness() == 0.65f && first->identifier() != second->identifier(),
            "Repeated prefab insertion lost placement or shared mutable state");
    }
    instance->setSubmeshTransform(glm::mat4(1));
    replayGeometry(stage, history, drawableNode, instanceNode);
    auto ownerLive = drawable->drawMaterial(0);
    auto instanceLive = instance->drawMaterial(0);
    const auto ownerBefore = ownerLive->materialAttributes().roughness();
    const auto instanceBefore = instanceLive->materialAttributes().roughness();
    require(ownerBefore != instanceBefore, "Fixture must have separate authored material values");
    require(ownerLive != instanceLive, "Instance must have independent live material ownership");

    ui::MaterialEditTargets targets;
    targets.selection = {manipulation::SelectionItem::forRenderable(*drawableNode, *drawable, 0),
        manipulation::SelectionItem::forRenderable(*instanceNode, *instance, 0)};
    require(targets.selection[0].lockRenderable() && targets.selection[1].lockRenderable(),
        "Replay fixture did not create selectable owner and instance submeshes");
    ui::MaterialEditIntent intent;
    const auto& materialNode = static_cast<const lib::MaterialNode&>(loaded.library.root().at(1));
    intent.patch = materialNode.materialModifier();
    applied(history.execute(std::make_unique<command::material::EditMaterials>(stage, targets, intent,
        nullptr, "Apply Library Material")));
    const auto ownerImage = ownerLive->texture(draw::TextureSlot::Albedo)->imageResource();
    const auto instanceImage = instanceLive->texture(draw::TextureSlot::Albedo)->imageResource();
    const auto checkForward = [&]
    {
        require(ownerLive->materialAttributes().roughness() == 0.2f &&
            instanceLive->materialAttributes().roughness() == 0.2f &&
            drawable->drawable()->materialDefinition(0).roughness() == 0.2f &&
            instance->effectiveMaterial(0).roughness() == 0.2f &&
            ownerLive->texture(draw::TextureSlot::Albedo)->imageResource() == ownerImage &&
            instanceLive->texture(draw::TextureSlot::Albedo)->imageResource() == instanceImage,
            "Mixed material command did not restore the exact forward state");
    };
    checkForward();
    applied(history.undo());
    require(ownerLive->materialAttributes().roughness() == ownerBefore &&
        instanceLive->materialAttributes().roughness() == instanceBefore,
        "Undo did not restore independent owner and instance materials");
    loaded = {};
    intent.patch.reset();
    fs::remove(catalogPath);
    fs::remove(textureFile);
    fs::remove(modelTextureFile);
    applied(history.redo());
    checkForward();

    require(dispatcher->shutdown().accepted(), "Could not retire replay history");
    dispatcher->releaseRetired();
    stage->cleanup();
}

class Probe final : public app::DrawOffscreenApplicationDelegate {
  public:
    Probe(fs::path fixture, fs::path scratch) : _fixture(std::move(fixture)), _scratch(std::move(scratch))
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
        replay(*engine, _fixture, _scratch);
    }

    void render(const draw::FrameContext&) override
    {
    }

    bool continueRendering() const override
    {
        return false;
    }

  private:
    fs::path _fixture;
    fs::path _scratch;
};

}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 3, "Expected fixture and scratch paths");
        bg2e::app::OffscreenApplication application;
        application.init(0, nullptr, "bg2e.composer.library-replay", std::make_shared<Probe>(argv[1], argv[2]));
        return application.run();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
