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

#include <bg2e/db/PrefabCapture.hpp>
#include <bg2e/draw/DrawableCache.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/math/glm.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/TransformComponent.hpp>

namespace bg2e::db::tests {
namespace {

std::shared_ptr<draw::Drawable> triangle()
{
    auto mesh = std::make_shared<geo::Mesh>();
    mesh->vertices = {
        {{0, 0, 0}, {0, 0, 1}, {0, 0}, {0, 0}, {1, 0, 0}},
        {{1, 0, 0}, {0, 0, 1}, {1, 0}, {1, 0}, {1, 0, 0}},
        {{0, 1, 0}, {0, 0, 1}, {0, 1}, {0, 1}, {1, 0, 0}}};
    mesh->indices = {0, 1, 2};
    mesh->submeshes = {{0, 3}};
    auto result = std::make_shared<draw::Drawable>();
    result->setName("Triangle");
    result->setMesh(mesh);
    result->setTransform(glm::translate(glm::mat4(1), glm::vec3(1, 0, 0)));
    result->setSubmeshTransform(glm::translate(glm::mat4(1), glm::vec3(0, 2, 0)));
    result->material().setRoughness(0.9f);
    result->setRayTracingEnabled(false);
    return result;
}

json::ObjectReader first(const json::ObjectReader& object, const char* field, size_t i = 0)
{
    const auto list = object.getArray(field);
    return json::ObjectReader(list ? list->getNode(i) : nullptr);
}

json::ObjectReader childObject(const json::ObjectReader& object, const char* field)
{
    return json::ObjectReader(object.getNode(field));
}

}

// Use a stopped, initialized engine and a nonexistent destination. Supply a
// realized SDK model node as linked to exercise the optional library case.
bool runPrefabCaptureProbe(draw::Engine& engine, const std::filesystem::path& destination,
    scene::Node* linked)
{
    using namespace detail;
    PrefabSnapshot snapshot;
    SceneSaveReport report;
    const auto capture = [&](scene::Node& node)
    {
        return capturePrefab(node, engine, destination, snapshot, report) &&
            encodePrefabSnapshot(snapshot, report.error) == GeometryResult::Success &&
            !std::filesystem::exists(destination);
    };
    scene::Node root("Root");
    auto transform = std::make_shared<scene::TransformComponent>(glm::scale(glm::mat4(1), glm::vec3(0)));
    root.addComponent(transform);
    const auto capturedScale = [&]()
    {
        const auto node = first(json::ObjectReader(snapshot.document), "scene");
        const auto matrix = first(node, "components").getMat4("transformMatrix");
        return matrix ? (*matrix)[0] : -1.0f;
    };
    if (!capture(root) || !snapshot.meshes.empty() || capturedScale() != 0.0f)
    {
        return false;
    }
    transform->setMatrix(glm::scale(glm::mat4(1), glm::vec3(0.15f)));
    if (!capture(root) || capturedScale() != 0.15f)
    {
        return false;
    }

    auto cache = engine.createDrawableCache();
    if (!cache)
    {
        return false;
    }
    auto shared = triangle();
    const auto registration = cache->registerProcedural(shared, "prefab-probe-shared");
    auto instance = std::make_shared<scene::DrawableInstanceComponent>();
    if (!registration || !instance->setResource(*cache, registration.handle).ok())
    {
        return false;
    }
    auto attributes = instance->effectiveMaterial(0);
    attributes.setRoughness(0.2f);
    instance->setMaterial(attributes);
    instance->prepareResources(engine);
    if (!instance->resourcesLoaded())
    {
        return false;
    }
    auto child = std::make_shared<scene::Node>("Instance first");
    child->addComponent(instance);
    root.addChild(child);
    if (!capture(root) || snapshot.meshes.size() != 1 || cache->queryUsage(registration.handle).jobs != 0)
    {
        return false;
    }

    auto owner = std::make_shared<scene::DrawableComponent>(shared);
    shared->material().setRoughness(0.4f);
    shared->setRayTracingEnabled(true);
    shared->setTransform(glm::translate(glm::mat4(1), glm::vec3(3, 0, 0)));
    auto ownerNode = std::make_shared<scene::Node>("Owner second");
    ownerNode->addComponent(owner);
    root.addChild(ownerNode);
    const auto image = std::make_shared<base::Texture>(destination / "clay.png");
    instance->material().setAlbedoTexture(image);
    for (int i = 0; i < 2; ++i)
    {
        auto independent = triangle();
        independent->material().setAlbedoTexture(image);
        auto node = std::make_shared<scene::Node>("Independent");
        node->addComponent(std::make_shared<scene::DrawableComponent>(independent));
        root.addChild(node);
    }
    if (!capture(root) || snapshot.meshes.size() != 3 || snapshot.images.size() != 1 ||
        image->imageFilePath() != (destination / "clay.png").string() || shared->material().roughness() != 0.4f ||
        cache->queryUsage(registration.handle).jobs != 0)
    {
        return false;
    }

    const json::ObjectReader document(snapshot.document);
    const auto tree = first(document, "scene");
    const auto link = first(first(tree, "children"), "components");
    const auto placement = first(first(tree, "children", 1), "components");
    const auto copyA = first(first(tree, "children", 2), "components").getString("drawableId");
    const auto copyB = first(first(tree, "children", 3), "components").getString("drawableId");
    const auto id = link.getString("drawableId");
    if (!id || !copyA || !copyB || copyA == copyB || copyA == id || copyB == id ||
        placement.getString("drawableId") != id || placement.getString("type") != "Drawable" ||
        link.getString("type") != "DrawableInstance" || !link.isUndefined("path") ||
        !placement.isUndefined("path") || !document.isUndefined("mainCamera") || !document.isUndefined("mainPlayer"))
    {
        return false;
    }
    const auto original = childObject(childObject(document, "drawables"), id->c_str());
    const auto face = first(original, "submeshes");
    const auto patch = first(link, "submeshes");
    const auto edited = first(placement, "submeshes");
    const auto roughness = [](const json::ObjectReader& part)
    {
        return childObject(part, "material").getNumber("roughness");
    };
    const auto originalMatrix = original.getMat4("transform");
    const auto ownerMatrix = placement.getMat4("transform");
    const auto localMatrix = edited.getMat4("transform");
    const auto texture = childObject(patch, "material").getString("albedoTexture");
    if (!face.isObject("buffers") || roughness(face) != 0.9f || roughness(edited) != 0.4f ||
        roughness(patch) != 0.2f || !patch.isUndefined("transform") ||
        original.getBool("rayTracingEnabled") != false || placement.getBool("rayTracingEnabled") != true ||
        !texture || !snapshot.images.contains(*texture) || !originalMatrix || (*originalMatrix)[12] != 1 ||
        !ownerMatrix || (*ownerMatrix)[12] != 3 || !localMatrix || (*localMatrix)[12] != 0 || (*localMatrix)[13] != 2)
    {
        return false;
    }
    const auto previous = snapshot.document->serialize();
    if (encodePrefabSnapshot(snapshot, report.error, [](size_t, std::string_view, size_t, size_t)
        {
            return false;
        }) != GeometryResult::Cancelled || snapshot.document->serialize() != previous)
    {
        return false;
    }
    auto invalid = std::make_shared<scene::Node>("Missing geometry");
    invalid->addComponent(std::make_shared<scene::DrawableInstanceComponent>());
    root.addChild(invalid);
    if (capturePrefab(root, engine, destination, snapshot, report) || report.error.empty() ||
        snapshot.document->serialize() != previous || cache->queryUsage(registration.handle).jobs != 0)
    {
        return false;
    }
    return !linked || (capture(*linked) && !snapshot.meshes.empty() &&
        snapshot.document->serialize().find("@library/") == std::string::npos);
}

}
