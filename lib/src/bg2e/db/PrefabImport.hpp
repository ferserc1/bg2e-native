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

#include "PrefabGeometry.hpp"
#include "PrefabSteps.hpp"
#include <bg2e/db/prefab.hpp>
#include <bg2e/draw/Drawable.hpp>

#include <exception>
#include <map>
#include <optional>
#include <vector>

namespace bg2e::db::detail {

struct PrefabAppearance {
    std::string name;
    glm::mat4 transform{1.0f};
    bool tracing = true;
    std::vector<draw::Drawable::SubmeshAttributes> parts;
};

struct PrefabResource {
    std::shared_ptr<geo::Mesh> mesh = std::make_shared<geo::Mesh>();
    PrefabAppearance original;
    std::optional<PrefabAppearance> owner;
};

struct PreparedPrefab {
    std::filesystem::path base;
    std::map<std::string, PrefabResource> resources;
    std::shared_ptr<json::JsonNode> tree;
    std::map<std::string, std::shared_ptr<json::JsonNode>> savedIds;
    size_t nodeCount = 0;
};

// Destroy this base after Node has released all components and descendants.
struct ProvisionalResources {
    std::map<std::string, draw::DrawableResourceHandle> unadopted;

    ~ProvisionalResources();
};

// One root per insertion. The node tree owns its components. Binding must
// check the weak placements before consuming and releasing these CPU records.
struct PrefabRoot final : ProvisionalResources, scene::Node {
    struct Placement {
        std::string drawableId;
        std::weak_ptr<scene::Component> component;
    };

    std::filesystem::path base;
    std::map<std::string, PrefabResource> resources;
    std::map<std::string, std::string> nodeIds;
    std::vector<Placement> placements;

    bool pending = true;
    bool bindingInProgress = false;

    using Factory = std::function<std::shared_ptr<scene::Component>(
        const std::shared_ptr<json::JsonNode>&, const std::string&, std::string&)>;
    static void restorePrefabNode(scene::Node& node, const std::shared_ptr<json::JsonNode>& record,
        scene::SceneLoadProgress* progress, const Factory& create,
        PrefabRoot* portable = nullptr, std::vector<std::string>* warnings = nullptr);

    PrefabSteps restore(PreparedPrefab& input, std::string& error, scene::SceneLoadProgress* progress,
        std::vector<std::string>* warnings = nullptr);
    PrefabSteps bind(draw::Engine& engine, std::shared_ptr<draw::DrawableCache> cache,
        std::string& error, scene::SceneLoadProgress* progress, std::function<bool()> cancelled, bool provisional = false,
        std::vector<std::string>* warnings = nullptr);
    bool realize(draw::Engine& engine, std::shared_ptr<draw::DrawableCache> cache,
        std::string& error, scene::SceneLoadProgress* progress, const std::function<bool()>& cancelled = {});
};

// Isolate third-party factories, attachment hooks and resource loaders.
template<class Work>
std::string tryPrefabComponent(Work&& work)
{
    try
    {
        return work();
    }
    catch (const std::exception& e)
    {
        return *e.what() ? e.what() : "Component failed";
    }
    catch (...)
    {
        return "Unknown component error";
    }
}

void prefabWarning(std::vector<std::string>* warnings, const std::string& message);
std::string loadPrefabComponent(scene::Component& component, draw::Engine& engine, scene::SceneLoadProgress* progress);
void discardPrefabComponent(const std::shared_ptr<scene::Component>& component, std::vector<std::string>* warnings);
std::shared_ptr<json::JsonNode> readPrefabForImport(const std::filesystem::path& path, std::string& error);

enum class PrefabReadMode
{
    Import,
    Audit
};

// Worker phase. Never consult component factories or the destination scene.
[[nodiscard]] bool preparePrefab(const std::filesystem::path& selection, PreparedPrefab& output,
    std::string& error, const GeometryProgress& progress = {}, const scene::SceneProgressCallback& notify = {},
    std::vector<std::string>* warnings = nullptr, PrefabReadMode mode = PrefabReadMode::Import);

// Owning thread only. No renderer, scene wrapper or playback validation.
[[nodiscard]] std::shared_ptr<PrefabRoot> constructPrefab(PreparedPrefab&& input,
    std::string& error, scene::SceneLoadProgress* progress = nullptr);

}
