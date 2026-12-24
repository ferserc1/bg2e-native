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

#include <bg2e/base/Texture.hpp>
#include <bg2e/db/LibraryPrefab.hpp>
#include <bg2e/db/LibraryResourceManager.hpp>
#include <bg2e/db/PrefabImport.hpp>
#include <bg2e/db/detail/PrefabOperation.hpp>
#include <bg2e/db/image.hpp>
#include <bg2e/draw/DrawableCaptureState.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/math/glm.hpp>
#include <bg2e/math/projections.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/ComponentEditing.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <bg2e/utils/utils.hpp>

#include <thread>

namespace bg2e::db::tests {
namespace {
namespace fs = std::filesystem;

bool checkTriangleTree(scene::Node& root)
{
    if (root.children().size() != 3)
    {
        return false;
    }
    const auto& nodes = root.children();
    const auto* owner = nodes[0]->drawable();
    const auto* linked = nodes[1]->drawableInstance();
    const auto* solo = nodes[2]->drawableInstance();
    if (!owner || !linked || !solo || !owner->resourcesLoaded() ||
        !linked->resourcesLoaded() || !solo->resourcesLoaded() ||
        owner->resourceHandle() != linked->resourceHandle() || linked->resourceHandle() == solo->resourceHandle())
    {
        return false;
    }
    const auto first = [&](size_t i, const scene::DrawableRenderComponent& component)
    {
        const auto mesh = component.geometry();
        const auto point = mesh->vertices.at(mesh->indices.at(0)).position;
        return glm::vec3(nodes[i]->worldMatrix() * component.submeshTransform(0) * glm::vec4(point, 1));
    };
    return first(0, *owner) == glm::vec3(2, 2, 0) && first(1, *linked) == glm::vec3(5, 1, 0) &&
        first(2, *solo) == glm::vec3(8, 1, 0) &&
        owner->drawable()->material().roughness() == 0.4f && linked->effectiveMaterial(0).roughness() == 0.2f &&
        solo->effectiveMaterial(0).roughness() == 0.9f &&
        linked->geometry()->vertices.at(1).texCoord1 == glm::vec2(1, 0) &&
        solo->geometry()->vertices.at(1).texCoord1 == glm::vec2(0.5f, 0);
}

bool exportToLibrary(draw::Engine& engine, scene::Node& branch, const fs::path& file, bool shared)
{
    saveLibrary(lib::Library{}, file);
    detail::LibraryPrefabTarget target;
    target.session = shared ? std::make_shared<LibraryEditSession>(LibrarySnapshot::open(file)) :
        std::make_shared<LibraryEditSession>(file);
    detail::PrefabOperation operation(branch, engine, target, {});
    if (!operation.finish() || target.result.added.size() != 1 || target.session->library().root().size() != 1)
    {
        return false;
    }
    const auto* entry = dynamic_cast<const lib::ModelNode*>(target.result.added.front().get());
    if (!entry)
    {
        return false;
    }
    const auto path = entry->file().resolvedPath();
    std::string error;
    if (path.extension() != ".bg2prefab" || resolvePrefabLoadPath(path.parent_path(), error) != path)
    {
        return false;
    }
    auto doc = readPrefabDocument(path, error);
    if (!doc || doc->serialize().find("@library/") != std::string::npos ||
        json::ObjectReader(doc).getObject("drawables")->size() != 2)
    {
        return false;
    }
    const auto review = shared ? LibraryResourceManager::analyzeShared(file) : LibraryResourceManager::analyze(file);
    if (!review.missingResources.empty() || !review.unusedFiles.empty() || review.resources.size() < 2)
    {
        return false;
    }
    if (!shared)
    {
        auto tree = loadPrefab(path, engine);
        return tree && checkTriangleTree(*tree);
    }
    const LibraryResolver resolver(LibrarySnapshot::open(file));
    auto cache = engine.createDrawableCache();
    auto first = LibraryPrefab::instantiate(resolver, entry->id(), cache);
    auto second = LibraryPrefab::instantiate(resolver, entry->id(), cache);
    return first && second && checkTriangleTree(*first) && checkTriangleTree(*second) &&
        first->children()[0]->drawable()->resourceHandle() != second->children()[0]->drawable()->resourceHandle();
}

bool bindingCases(draw::Engine& engine, const fs::path& root, const fs::path& fixtures)
{
    const auto folder = root / "Triangles";
    std::string error;
    auto document = readPrefabDocument(fixtures / "Triangles", error);
    if (!document)
    {
        return false;
    }
    // The owner's tracing flag intentionally differs from the original.
    json::ObjectReader(document).getObject("drawables")->getObject("mesh-1")
        ->getNode("rayTracingEnabled")->setValue(false);
    const auto children = json::ObjectReader(document).getArray("scene")->getObject(0)->getArray("children");
    const auto patch = children->getObject(1)->getArray("components")->getObject(1)
        ->getArray("submeshes")->getObject(0)->getObject("material");
    patch->node()->objectValue()["albedoTexture"] = json::JSON("images/red.png");
    patch->node()->objectValue()["albedoTextureSettings"] = json::JSON(json::JsonObject{
        {"mag", json::JSON(1)}, {"bias", json::JSON(0.25f)}});

    // Keep an image in the original definition even when its only placement clears it.
    auto original = json::ObjectReader(document).getObject("drawables")->getObject("mesh-2")
        ->getArray("submeshes")->getObject(0)->getObject("material");
    original->node()->objectValue()["albedoTexture"] = json::JSON("images/red.png");
    original->node()->objectValue()["albedoTextureSettings"] = json::JSON(json::JsonObject{
        {"mipmaps", json::JSON(false)}, {"mag", json::JSON(0)}, {"min", json::JSON(0)},
        {"minLod", json::JSON(0)}, {"maxLod", json::JSON(0)}, {"bias", json::JSON(0)},
        {"u", json::JSON(0)}, {"v", json::JSON(0)}, {"w", json::JSON(0)}, {"color", json::JSON(1)}});
    const auto solo = children->getObject(2)->getArray("components")->getObject(1)
        ->getArray("submeshes")->getObject(0);
    auto cleared = std::make_shared<json::JsonNode>();
    cleared->setNull();
    solo->node()->objectValue()["material"] = json::JSON(json::JsonObject{{"albedoTexture", cleared}});
    if (!writePrefabDocument(document, folder, error))
    {
        return false;
    }
    std::error_code ec;
    fs::create_directory(folder / "images", ec);
    const uint8_t red[] = {255, 0, 0, 255};
    saveImage(folder / "images/red.png", red, 1, 1, 4);

    auto cache = engine.createDrawableCache();
    auto first = loadPrefab(folder, engine, nullptr, cache);
    if (!first || first->parent() || first->scene() || !checkTriangleTree(*first) || cache->entries().size() != 2)
    {
        return false;
    }
    using Operation = detail::PrefabOperation;
    using Step = Operation::Step;
    int last = -1;
    bool ordered = true;
    const auto notify = [&](const std::string&, int value, int total)
    {
        ordered = ordered && value >= last && total == 10000 && value <= total;
        last = value;
    };
    const auto runWorker = [](Operation& operation)
    {
        std::thread worker([&operation]()
        {
            operation.advance();
        });
        worker.join();
    };
    {
        Operation rejected(folder, &engine, cache, notify);
        runWorker(rejected);
        while (rejected.next() == Step::Owner)
        {
            rejected.advance();
        }
        if (rejected.next() != Step::Ready || !rejected.candidate() || cache->entries().size() != 4)
        {
            return false;
        }
        rejected.cancel();
        rejected.accept();
        if (rejected.next() != Step::Cancelled || rejected.candidate() || last >= 10000 || !ordered)
        {
            return false;
        }
    }
    if (cache->entries().size() != 2)
    {
        return false;
    }
    const auto destination = root / "Cancelled";
    last = -1;
    Operation cancelled(*first, engine, destination, notify);
    runWorker(cancelled);
    while (cancelled.next() == Step::Owner)
    {
        cancelled.advance();
    }
    if (cancelled.next() != Step::Worker)
    {
        return false;
    }
    runWorker(cancelled);
    if (cancelled.next() != Step::Owner || last != 9900)
    {
        return false;
    }
    cancelled.cancel();
    cancelled.advance();
    runWorker(cancelled);
    if (cancelled.next() != Step::Cancelled || !ordered || last >= 10000 ||
        !cancelled.report().error.empty() || fs::exists(destination, ec) || ec)
    {
        return false;
    }

    auto* owner = first->children()[0]->drawable();
    auto* linked = first->children()[1]->drawableInstance();
    const auto handle = owner->resourceHandle();
    const auto info = cache->inspect(handle);
    if (!info || !info->originalSubmeshes || !info->lookupAliases.empty() || !info->sourcePath.empty() ||
        draw::detail::DrawableCaptureState::originalTracing(handle) != false ||
        !owner->drawable()->authoredRayTracingEnabled() || !linked->authoredRayTracingEnabled() ||
        info->originalSubmeshes->at(0).material.roughness() != 0.9f || info->usage.sceneOwners != 1 ||
        info->usage.sceneInstances != 1 || info->usage.jobs || !owner->resourcePath().empty() ||
        !linked->effectiveMaterial(0).albedoTexture() || owner->drawable()->material().albedoTexture() ||
        first->children()[2]->drawableInstance()->authoredRayTracingEnabled())
    {
        return false;
    }
    auto standalone = loadPrefab(folder, engine);
    if (!standalone || !standalone->drawableCacheContext() || standalone->drawableCacheContext() == cache ||
        !checkTriangleTree(*standalone))
    {
        return false;
    }
    if (!detail::isBoundPrefabRoot(*standalone))
    {
        return false;
    }
    scene::editing::validateBranch(*standalone);
    auto idleCache = standalone->drawableCacheContext();
    const auto unrelated = standalone->children()[0]->drawable()->resourceHandle();
    standalone.reset();
    if (!unrelated.valid() || !idleCache->queryUsage(unrelated).unused())
    {
        return false;
    }
    auto second = std::dynamic_pointer_cast<detail::PrefabRoot>(loadPrefab(folder));
    if (!second || detail::isBoundPrefabRoot(*second))
    {
        return false;
    }
    bool cancel = false;
    scene::SceneLoadProgress progress;
    progress.callback = [&](const std::string& phase, int, int)
    {
        cancel = phase == "Load prefab component resources";
    };
    if (second->realize(engine, cache, error, &progress, [&]()
        {
            return cancel;
        }) || !cancel || !second->pending || cache->entries().size() != 2 || !handle.valid())
    {
        return false;
    }
    second->setDrawableCacheContext(cache);
    second->loadResources(engine);
    if (second->pending || !checkTriangleTree(*second) || cache->entries().size() != 4 ||
        second->children()[0]->drawable()->resourceHandle() == handle)
    {
        return false;
    }

    auto broken = std::dynamic_pointer_cast<detail::PrefabRoot>(loadPrefab(folder));
    if (!broken || !broken->children()[1]->drawableInstance()->clearResource().ok() ||
        !broken->realize(engine, idleCache, error, nullptr) || !error.empty() ||
        broken->children()[1]->drawableInstance() || !broken->children()[1]->transform() ||
        !broken->children()[0]->drawable() || !broken->children()[2]->drawableInstance() ||
        idleCache->entries().size() != 4 || !unrelated.valid() || !idleCache->queryUsage(unrelated).unused())
    {
        return false;
    }
    auto edited = std::make_shared<geo::Mesh>(*owner->geometry());
    edited->vertices[0].position.z = 2.f;
    owner->drawable()->setMesh(edited);
    if (!cache->refresh(handle))
    {
        return false;
    }
    linked->prepareResources(engine);
    linked->material().setRoughness(0.7f);
    linked->prepareResources(engine);
    if (linked->geometry()->vertices[0].position.z != 2.f || linked->effectiveMaterial(0).roughness() != 0.7f ||
        owner->drawable()->material().roughness() != 0.4f || !checkTriangleTree(*second))
    {
        return false;
    }

    // Undo and redo retain the same node, registration and material state.
    auto retained = first->children()[0];
    first->removeChild(retained);
    first->addChild(retained);
    if (retained->drawable()->resourceHandle() != handle)
    {
        return false;
    }
    first->removeChild(retained);
    retained.reset();
    if (!linked->resourcesLoaded() || cache->queryUsage(handle).sceneOwners != 0)
    {
        return false;
    }

    SceneSaveReport report;
    const auto sceneFile = root / "Export" / "Export.json";
    fs::create_directory(sceneFile.parent_path(), ec);
    if (saveSceneReferences(second.get(), root / "references.json", nullptr, report) && report.warnings.empty())
    {
        return false;
    }
    auto destinationRoot = std::make_shared<scene::Node>("Destination");
    destinationRoot->setDrawableCacheContext(cache);
    destinationRoot->addComponent(new scene::TransformComponent());
    destinationRoot->addComponent(new scene::CameraComponent());
    destinationRoot->camera()->setProjection(new math::PerspectiveProjection());
    scene::Scene destinationScene;
    destinationScene.setSceneRoot(destinationRoot);
    destinationScene.setMainCamera(destinationRoot->camera());
    destinationRoot->addChild(second);
    if (!saveScene(destinationRoot.get(), engine, sceneFile, nullptr, report) || !report.warnings.empty())
    {
        return false;
    }
    if (!exportToLibrary(engine, *second, root / "Local.json", false) ||
        !exportToLibrary(engine, *second, root / "Shared.json", true))
    {
        return false;
    }
    const auto portable = root / "Portable";
    const auto moved = root / "Moved" / "Portable";
    const auto resaved = root / "Resaved";
    int completions = 0;
    last = -1;
    auto saved = [&](const std::string& label, int done, int total)
    {
        notify(label, done, total);
        completions += done == total;
    };
    if (!savePrefab(second.get(), engine, root / "Portable.bg2prefab", saved, report) ||
        !ordered || completions != 1 || !report.warnings.empty() || !fs::create_directory(moved.parent_path(), ec))
    {
        return false;
    }
    fs::rename(portable, moved, ec);
    if (ec)
    {
        return false;
    }
    fs::rename(folder, root / "unavailable", ec);
    if (ec)
    {
        return false;
    }
    const auto verifyPackage = [&](const fs::path& directory)
    {
        auto tree = loadPrefab(directory, engine);
        if (!tree || !checkTriangleTree(*tree))
        {
            return std::shared_ptr<scene::Node>{};
        }
        const auto texture = tree->children()[1]->drawableInstance()->effectiveMaterial(0).albedoTexture();
        const auto* only = tree->children()[2]->drawableInstance();
        const auto entry = tree->drawableCacheContext()->inspect(only->resourceHandle());
        if (!texture || texture->magFilter() != base::Texture::FilterNearest || texture->mipLodBias() != 0.25f ||
            !fs::is_regular_file(texture->imageFilePath(), ec) || ec ||
            fs::path(texture->imageFilePath()).parent_path() != directory ||
            !entry || !entry->originalSubmeshes || entry->originalSubmeshes->empty() ||
            !entry->originalSubmeshes->front().material.albedoTexture() || only->effectiveMaterial(0).albedoTexture())
        {
            return std::shared_ptr<scene::Node>{};
        }
        return tree;
    };
    auto relocated = verifyPackage(moved);
    if (!relocated || !savePrefab(relocated.get(), engine, resaved, nullptr, report) || !report.warnings.empty())
    {
        return false;
    }
    relocated.reset();
    fs::rename(moved, root / "offline", ec);
    if (ec || !verifyPackage(resaved))
    {
        return false;
    }

    auto reopened = loadScene(sceneFile, engine);
    if (!reopened || reopened->rootNode()->children().size() != 1)
    {
        return false;
    }
    const auto& parent = reopened->rootNode()->children()[0];
    if (!parent->camera() || reopened->mainCamera() != parent->camera() || parent->children().size() != 1)
    {
        return false;
    }
    auto& restored = *parent->children()[0];
    if (!checkTriangleTree(restored))
    {
        return false;
    }
    const auto image = restored.children()[1]->drawableInstance()->effectiveMaterial(0).albedoTexture();
    return image && fs::is_regular_file(image->imageFilePath(), ec) &&
        fs::path(image->imageFilePath()).parent_path() == sceneFile.parent_path();
}
}

// Run at a stopped boundary with a live draw engine and doc/api/db/fixtures.
bool runPrefabBindingProbe(draw::Engine& engine, const std::filesystem::path& parent,
    const std::filesystem::path& fixtures)
{
    std::error_code ec;
    const auto scratch = std::filesystem::canonical(parent, ec) / utils::uniqueId();
    if (ec || !std::filesystem::create_directory(scratch, ec))
    {
        return false;
    }
    const bool passed = bindingCases(engine, scratch, fixtures);
    std::filesystem::remove_all(scratch, ec);
    return passed && !ec;
}

}
