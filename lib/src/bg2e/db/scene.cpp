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

#include <bg2e/db/scene.hpp>
#include <bg2e/db/detail/EditableScene.hpp>
#include <bg2e/scene/detail/ProjectSceneHost.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include "ModelDependencies.hpp"
#include <bg2e/db/SceneResourceManager.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/DrawableRegistry.hpp>
#include <bg2e/scene/FindNodeComponentVisitor.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/json/JsonNode.hpp>
#include <bg2e/json/JsonParser.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/base/Log.hpp>

#include <fstream>
#include <stdexcept>
#include <iterator>

namespace bg2e::db {

static int countJsonNodes(std::shared_ptr<bg2e::json::JsonNode> jsonNode)
{
    json::ObjectReader reader(jsonNode);
    if (!reader.isValid())
    {
        return 0;
    }
    int count = 1;
    if (auto children = reader.getArray("children"))
    {
        for (std::size_t i = 0; i < children->size(); ++i)
        {
            if (auto child = children->getObject(i))
            {
                count += countJsonNodes(child->node());
            }
        }
    }
    return count;
}

static void validateSceneDocument(const std::shared_ptr<json::JsonNode>& document)
{
    json::ObjectReader reader(document);
    if (!reader.isValid() || !reader.getArray("scene"))
    {
        throw std::invalid_argument("Scene document requires an object containing a scene array");
    }
    if (auto type = reader.getNode("fileType"); type && (!type->isString() || type->stringValue() != "bg2e::scene"))
    {
        throw std::invalid_argument("Unsupported scene document type");
    }
}

bool validateSceneForPlayback(const std::shared_ptr<json::JsonNode>& document,
    const std::filesystem::path& file, std::string& error)
try
{
    error.clear();
    validateSceneDocument(document);
    const json::ObjectReader reader(document);
    const auto nodes = reader.getArray("scene");
    // This walks records and consults the registry without invoking component factories.
    detail::checkEditableNodes(*nodes);

    const auto preferred = reader.getString("mainCamera").value_or("");
    bool preferredSeen = false;
    bool found = false;
    bool hasProjection = false;
    const auto inspect = [&](const auto& self, const json::ArrayReader& list, bool parentEnabled) -> void
    {
        for (size_t i = 0; i < list.size(); ++i)
        {
            const auto node = list.getObject(i);
            const bool enabled = parentEnabled && node->getBool("enabled").value_or(true);
            // Scene::deserialize keeps the first node with a given ID and falls back
            // to the first enabled camera if mainCamera does not resolve.
            const bool selected = !preferredSeen && !preferred.empty() && node->getString("id") == preferred;
            preferredSeen |= selected;
            if (const auto components = node->getArray("components"))
            {
                for (size_t j = 0; j < components->size(); ++j)
                {
                    const auto component = components->getObject(j);
                    if (component->getString("type") == "Camera")
                    {
                        base::Camera camera;
                        if (auto data = component->getObject("cameraData"))
                        {
                            camera.deserialize(data->node());
                        }
                        if (enabled && (!found || selected))
                        {
                            found = true;
                            hasProjection = camera.projection() != nullptr;
                        }
                    }
                }
            }
            if (const auto children = node->getArray("children"))
            {
                self(self, *children, enabled);
            }
        }
    };
    inspect(inspect, *nodes, true);
    if (!found || !hasProjection)
    {
        error = found ? "The scene camera requires a projection." : "The scene requires an enabled camera.";
        return false;
    }

    // Only inspect direct references. SceneResourceManager::analyze would open
    // models, follow embedded dependencies and fingerprint resource contents.
    const auto resolver = LibraryResolver::forDocument(file);
    for (size_t i = 0; i < nodes->size(); ++i)
    {
        const auto references = resolver.sceneReferences(nodes->getNode(i), file.parent_path());
        for (const auto& warning : references.warnings)
        {
            // Registered plugin schemas may have no built-in file inspector.
            if (!warning.starts_with("Unsupported component: "))
            {
                error = warning;
                return false;
            }
        }
        for (const auto& path : references.files)
        {
            std::error_code ec;
            if (!std::filesystem::is_regular_file(path, ec))
            {
                error = "Missing scene resource: " + path.string();
                return false;
            }
        }
    }
    return true;
}
catch (const std::exception& failure)
{
    error = failure.what();
    return false;
}

std::shared_ptr<json::JsonNode> readSceneDocument(const std::filesystem::path& filePath)
{
    std::ifstream input(filePath, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Could not open scene document: " + filePath.string());
    }
    std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (input.bad())
    {
        throw std::runtime_error("Could not read scene document: " + filePath.string());
    }
    auto document = json::JsonParser(content).parse();
    validateSceneDocument(document);
    return document;
}

void writeSceneDocument(std::shared_ptr<json::JsonNode> document, const std::filesystem::path& filePath)
{
    validateSceneDocument(document);
    try
    {
        std::ofstream output;
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output.open(filePath, std::ios::binary);
        output << document->toString();
        output.close();
    }
    catch (const std::ios_base::failure& error)
    {
        throw std::runtime_error("Could not write scene document '" + filePath.string() + "': " + error.what());
    }
}

static int countSubmeshTextures(const std::shared_ptr<json::JsonNode>& data)
{
    const json::ObjectReader node(data);
    int count = 0;
    if (const auto components = node.getArray("components"))
    {
        for (size_t i = 0; i < components->size(); ++i)
        {
            const auto component = components->getObject(i);
            if (!component || (component->getString("type") != "DrawableInstance" &&
                component->getString("type") != "PrimitiveDrawable"))
            {
                continue;
            }
            if (const auto submeshes = component->getArray("submeshes"))
            {
                for (size_t sub = 0; sub < submeshes->size(); ++sub)
                {
                    const auto item = submeshes->getObject(sub);
                    const auto material = item ? item->getObject("material") : std::nullopt;
                    if (!material)
                    {
                        continue;
                    }
                    for (const auto* key : {"albedoTexture", "metalnessTexture", "roughnessTexture",
                        "normalTexture", "ambientOcclussion", "lightEmissionTexture"})
                    {
                        const auto path = material->getString(key);
                        count += path && !path->empty() ? 1 : 0;
                    }
                }
            }
        }
    }
    if (const auto children = node.getArray("children"))
    {
        for (size_t i = 0; i < children->size(); ++i)
        {
            count += countSubmeshTextures(children->getNode(i));
        }
    }
    return count;
}


static int countDrawTextures(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& basePath,
    const LibraryResolver& resolver)
{
    int result = countSubmeshTextures(data);
    for (const auto& model : resolver.sceneReferences(data, basePath).models)
    {
        if (detail::lowercaseExtension(model) == ".bg2")
        {
            result += countMeshTextures(model);
        }
    }
    return result;
}

static std::shared_ptr<scene::Scene> loadSceneRepresentation(const std::filesystem::path& filePath,
    draw::Engine* engine, scene::SceneProgressCallback onProgress)
{
    auto document = readSceneDocument(filePath);
    const auto resolver = LibraryResolver::forDocument(filePath);
    scene::SceneLoadProgress progress;
    progress.callback = onProgress;
    if (onProgress)
    {
        auto nodes = json::ObjectReader(document).getArray("scene");
        for (std::size_t i = 0; i < nodes->size(); ++i)
        {
            auto node = nodes->getObject(i);
            if (node)
            {
                progress.total += countJsonNodes(node->node());
                if (engine)
                {
                    progress.total += countDrawTextures(node->node(), filePath.parent_path(), resolver);
                }
            }
        }
    }
    auto result = scene::Scene::deserialize(document, filePath.parent_path(), resolver, onProgress ? &progress : nullptr);
    scene::detail::ProjectSceneHost::setDocument(*result, filePath);
    if (engine)
    {
        result->rootNode()->loadResources(*engine, onProgress ? &progress : nullptr);
    }
    return result;
}

std::shared_ptr<scene::Scene> loadScene(const std::filesystem::path& filePath, scene::SceneProgressCallback onProgress)
{
    return loadSceneRepresentation(filePath, nullptr, onProgress);
}

std::shared_ptr<scene::Scene> loadScene(const std::filesystem::path& basePath, const std::string& fileName,
    scene::SceneProgressCallback onProgress)
{
    return loadScene(basePath / fileName, onProgress);
}

std::shared_ptr<scene::Scene> loadScene(const std::filesystem::path& filePath, draw::Engine& engine,
    scene::SceneProgressCallback onProgress)
{
    return loadSceneRepresentation(filePath, &engine, onProgress);
}

std::shared_ptr<scene::Scene> loadScene(const std::filesystem::path& basePath, const std::string& fileName,
    draw::Engine& engine, scene::SceneProgressCallback onProgress)
{
    return loadScene(basePath / fileName, engine, onProgress);
}

}
