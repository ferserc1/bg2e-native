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

#include <bg2e/db/scene.hpp>
#include <bg2e/base/Log.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>

#include <set>
#include <stdexcept>
#include <utility>

namespace bg2e::db {
class LibrarySnapshot;
}

namespace bg2e::db::detail {

// Internal authoring checks. Runtime clients retain permissive schema loading.
inline int checkEditableNodes(const json::ArrayReader& nodes)
{
    int count = 0;
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        auto node = nodes.getObject(i);
        if (!node)
        {
            throw std::invalid_argument("Invalid scene node at index " + std::to_string(i));
        }
        ++count;
        const auto label = node->getString("name").value_or("<unnamed>") + " [" +
            node->getString("id").value_or(std::to_string(i)) + "]";
        if (node->getNode("components"))
        {
            auto components = node->getArray("components");
            if (!components)
            {
                throw std::invalid_argument(label + ": invalid components array");
            }
            std::set<std::string> seen;
            for (size_t j = 0; j < components->size(); ++j)
            {
                const auto record = components->getObject(j);
                const auto type = record ? record->getString("type").value_or("") : "";
                if (type.empty())
                {
                    throw std::invalid_argument(label + ": missing component type at index " + std::to_string(j));
                }
                if (!scene::ComponentFactoryRegistry::get().contains(type))
                {
                    throw std::invalid_argument(label + ": missing component type " + type +
                        ". Install or enable its provider plugin and restart Composer.");
                }
                if (!seen.insert(type).second)
                {
                    throw std::invalid_argument(label + ": duplicate component " + type);
                }
            }
        }
        if (node->getNode("children"))
        {
            auto children = node->getArray("children");
            if (!children)
            {
                throw std::invalid_argument(label + ": invalid children array");
            }
            count += checkEditableNodes(*children);
        }
    }
    return count;
}

// Copy only the node records for a new prefab instance.
// Never rewrite component fields or mutate a reusable source document.
inline std::shared_ptr<json::JsonNode> copyImportNodes(const json::ArrayReader& nodes, int& count)
{
    json::JsonList result;
    result.reserve(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const auto record = nodes.getObject(i);
        if (!record)
        {
            bg2e_log_warning << "Skipping invalid prefab node at index " << i << bg2e_log_end;
            continue;
        }
        ++count;
        const auto& node = *record;
        auto fields = node.node()->objectValue();
        fields.erase("id");
        if (auto children = node.getArray("children"))
        {
            fields["children"] = copyImportNodes(*children, count);
        }
        result.push_back(json::JSON(std::move(fields)));
    }
    return json::JSON(std::move(result));
}

inline std::shared_ptr<json::JsonNode> importNodeRecords(const json::ArrayReader& nodes)
{
    int count = 0;
    return copyImportNodes(nodes, count);
}

// Legacy scene JSON import. Full document checks stay independent of insertion.
BG2E_API std::shared_ptr<scene::Node> importLegacyPrefab(const json::ArrayReader& nodes,
    const std::filesystem::path& folder, const LibraryResolver& resolver,
    std::shared_ptr<draw::DrawableCache> cache, scene::SceneLoadProgress* progress, bool linked);

// Internal Composer bridge. Validate the actual staged records before commit.
BG2E_API bool saveEditableScene(scene::Node* root, draw::Engine& engine,
    const std::filesystem::path& path, SceneSaveReport& report) noexcept;
BG2E_API bool saveEditableScene(scene::Node* root, draw::Engine& engine,
    const std::filesystem::path& path, SceneSaveReport& report, std::shared_ptr<const LibrarySnapshot> catalog) noexcept;

}
