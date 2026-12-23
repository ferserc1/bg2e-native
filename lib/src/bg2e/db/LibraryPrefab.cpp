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

#include "PrefabConversion.hpp"
#include "LibraryStorage.hpp"
#include "../json/StrictJsonParser.hpp"
#include "../lib/LibraryPaths.hpp"

#include <bg2e/db/detail/EditableScene.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/Node.hpp>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <set>

namespace bg2e::db {
namespace {
namespace fs = std::filesystem;
using Value = std::shared_ptr<json::JsonNode>;

struct Records {
    std::vector<Value> models;
    std::vector<Value> files;
    std::vector<Value> fonts;
    std::set<std::string> ids;
    std::set<std::string> unknownComponents;

    void file(const Value& value)
    {
        if (!value || !value->isString() || value->stringValue().empty() ||
            value->stringValue().find('\0') != std::string::npos)
        {
            throw std::invalid_argument("Invalid prefab resource path");
        }
        files.push_back(value);
    }

    void material(const Value& value)
    {
        if (!value)
        {
            return;
        }
        const json::ObjectReader object(value);
        if (!object.isValid())
        {
            throw std::invalid_argument("Malformed prefab material");
        }
        for (const auto* key : {"albedoTexture", "metalnessTexture", "roughnessTexture", "normalTexture",
            "ambientOcclussion", "lightEmissionTexture"})
        {
            if (auto path = object.getNode(key); path && !object.isNull(key))
            {
                file(path);
            }
        }
    }

    void component(const json::ObjectReader& item, const std::string& type)
    {
        if ((item.getNode("priority") && !item.getInteger<uint32_t>("priority")) ||
            (type == "Transform" && item.getNode("transformMatrix") && !item.isMat4("transformMatrix")))
        {
            throw std::invalid_argument("Malformed prefab component: " + type);
        }
        if (type == "GeometryBuilderComponent" || type == "Prefab" || type == "PrefabInstance")
        {
            throw std::invalid_argument("Unsupported mutable owner or nested prefab: " + type);
        }
        for (const auto* key : {"nodeId", "targetNodeId", "sourceNodeId", "nodeIds"})
        {
            if (item.getNode(key))
            {
                throw std::invalid_argument("Prefab has no node ID remapping rule for " + type + "." + key);
            }
        }
        if (type == "Drawable" || type == "DrawableInstance" || type == "PrimitiveDrawable")
        {
            if (item.getNode("rayTracingEnabled") && !item.isBool("rayTracingEnabled"))
            {
                throw std::invalid_argument("Invalid tracing flag");
            }
            if (type != "PrimitiveDrawable")
            {
                models.push_back(item.node());
            }
            if (auto parts = item.getArray("submeshes"))
            {
                for (size_t i = 0; i < parts->size(); ++i)
                {
                    const auto part = parts->getObject(i);
                    if (!part || (part->getNode("transform") && !part->isMat4("transform")) ||
                        (part->getNode("visible") && !part->isBool("visible")))
                    {
                        throw std::invalid_argument("Invalid prefab submesh");
                    }
                    material(part->getNode("material"));
                }
            }
            else if (item.getNode("submeshes"))
            {
                throw std::invalid_argument("Invalid prefab submeshes");
            }
        }
        else if (type == "Text")
        {
            material(item.getNode("material"));
        }
        else if (type == "Environment")
        {
            for (const auto* key : {"equirectangularTexture", "environmentImage"})
            {
                if (item.getNode(key) && item.getString(key) != "")
                {
                    file(item.getNode(key));
                }
            }
        }
        else if (type == "TextFonts")
        {
            const auto list = item.getArray("fonts");
            if (!list)
            {
                throw std::invalid_argument("Malformed font list");
            }
            for (size_t i = 0; i < list->size(); ++i)
            {
                const auto font = list->getObject(i);
                if (!font)
                {
                    throw std::invalid_argument("Malformed font record");
                }
                file(font->getNode("path"));
                fonts.push_back(font->node());
                if (auto notices = font->getArray("notices"))
                {
                    for (const auto& notice : notices->node()->listValue())
                    {
                        file(notice);
                    }
                }
                else if (font->getNode("notices"))
                {
                    throw std::invalid_argument("Malformed font notices");
                }
            }
        }
        else if (!detail::componentWithoutFiles(type))
        {
            unknownComponents.insert(type);
        }
    }

    void visit(const json::ArrayReader& nodes, unsigned depth)
    {
        if (depth > 128)
        {
            throw std::invalid_argument("Prefab hierarchy too deep");
        }
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            const auto node = nodes.getObject(i);
            if (!node || (node->getNode("type") && node->getString("type") != "Node") ||
                (node->getNode("name") && !node->isString("name")) ||
                (node->getNode("enabled") && !node->isBool("enabled")) ||
                (node->getNode("steady") && !node->isBool("steady")) ||
                (node->getNode("components") && !node->isArray("components")) ||
                (node->getNode("children") && !node->isArray("children")))
            {
                throw std::invalid_argument("Malformed prefab node");
            }
            if (node->getNode("id"))
            {
                const auto id = node->getString("id").value_or("");
                if (id.empty() || !ids.insert(id).second)
                {
                    throw std::invalid_argument("Empty or duplicate prefab node ID");
                }
            }
            if (const auto components = node->getArray("components"))
            {
                std::set<std::string> seen;
                for (size_t j = 0; j < components->size(); ++j)
                {
                    const auto item = components->getObject(j);
                    const auto type = item ? item->getString("type").value_or("") : "";
                    if (type.empty() || !seen.insert(type == "Drawable" ? "DrawableInstance" : type).second)
                    {
                        throw std::invalid_argument("Missing or duplicate prefab component: " + type);
                    }
                    component(*item, type);
                }
            }
            if (const auto children = node->getArray("children"))
            {
                visit(*children, depth + 1);
            }
        }
    }

    explicit Records(const Value& document)
    {
        const json::ObjectReader reader(document);
        const auto nodes = reader.getArray("scene");
        if (!nodes || !nodes->size() || (reader.getNode("fileType") && reader.getString("fileType") != "bg2e::scene"))
        {
            throw std::invalid_argument("Expected a nonempty prefab scene document");
        }
        visit(*nodes, 0);
    }
};

std::string linkedId(const Value& model)
{
    const json::ObjectReader reader(model);
    const auto path = reader.getString("path").value_or("");
    if (reader.getString("type") != "DrawableInstance" || !path.starts_with("@library/"))
    {
        throw std::invalid_argument("Prefab geometry must reference a registered BG2 instance");
    }
    const auto id = path.substr(9);
    lib::detail::validateId(id);
    return id;
}

void checkExpanded(const scene::Node& parent, const json::ArrayReader& nodes)
{
    if (parent.children().size() != nodes.size())
    {
        throw std::runtime_error("Prefab expansion lost scene nodes");
    }
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const auto record = nodes.getObject(i).value();
        const auto& node = parent.children().at(i);
        if (const auto components = record.getArray("components"))
        {
            for (size_t j = 0; j < components->size(); ++j)
            {
                const auto type = components->getObject(j)->getString("type").value();
                const auto& actual = node->orderedComponents();
                if (std::none_of(actual.begin(), actual.end(), [&](const auto& component)
                    {
                        return component->typeName() == type;
                    }))
                {
                    throw std::runtime_error("Failed to instantiate prefab component: " + type);
                }
            }
        }
        if (const auto children = record.getArray("children"))
        {
            checkExpanded(*node, *children);
        }
    }
}

void checkLoaded(scene::Node& node)
{
    if (auto* instance = node.drawableInstance(); instance && !instance->resourcesLoaded())
    {
        throw std::runtime_error("Cannot realize prefab instance " + instance->libraryReference());
    }
    for (const auto& child : node.children())
    {
        checkLoaded(*child);
    }
}

}

detail::PrefabDependencies detail::prefabDependencies(const fs::path& file)
{
    const Records records(LibraryPrefab::readDocument(file));
    PrefabDependencies result;
    result.opaqueComponents = records.unknownComponents;
    for (const auto& value : records.files)
    {
        const fs::path path = value->stringValue();
        if (path.has_root_path())
        {
            result.warnings.push_back("Absolute prefab sidecar: " + path.string());
        }
        result.files.push_back(file.parent_path() / path);
    }
    for (const auto& model : records.models)
    {
        try
        {
            result.ids.insert(linkedId(model));
        }
        catch (const std::invalid_argument& error)
        {
            result.warnings.push_back(error.what());
        }
    }
    return result;
}

void detail::validatePrefab(const LibraryPrefabImport& prefab, const std::vector<std::string>& paths)
{
    const Records records(prefab.document);
    if (records.models.size() != paths.size())
    {
        throw std::invalid_argument("Prefab placement count differs from the import plan");
    }
    for (size_t i = 0; i < paths.size(); ++i)
    {
        if (linkedId(records.models[i]) != paths[i])
        {
            throw std::invalid_argument("Prefab placement does not match planned model " + paths[i]);
        }
    }
    for (const auto& file : records.files)
    {
        if (!prefab.sidecars.contains(file->stringValue()))
        {
            throw std::invalid_argument("Missing prefab sidecar: " + file->stringValue());
        }
    }
}

LibraryEditResult detail::convertPrefab(LibraryEditSession& session, const std::optional<lib::NodeHandle>& parent,
    LibraryPrefabImport prefab, const fs::path& base, const LibraryResolver& source,
    const std::map<fs::path, LibraryGeometryUse>& captured)
{
    // Component serializers can return nodes shared with their live state.
    prefab.document = json::detail::StrictJsonParser(prefab.document->serialize()).parse();
    Records records(prefab.document);
    auto& fields = prefab.document->objectValue();
    fields.erase("mainCamera");
    fields.erase("mainPlayer");
    std::vector<LibraryGeometryUse> uses;
    for (const auto& model : records.models)
    {
        const json::ObjectReader item(model);
        auto path = item.getString("path").value_or("");
        if (path.empty() && item.getString("type") == "Drawable" && !item.getNode("path"))
        {
            const auto legacy = item.getString("name").value_or("");
            if (!legacy.empty())
            {
                path = fs::path(legacy).replace_extension(".bg2").generic_string();
            }
        }
        if (path.empty() || path.find('\0') != std::string::npos)
        {
            throw std::invalid_argument("Prefab geometry needs a BG2 path");
        }
        const auto file = source.resolveModel(path, base, "prefab", *item.getString("type"));
        if (auto found = captured.find(file); found != captured.end())
        {
            uses.push_back(found->second);
        }
        else
        {
            LibraryGeometryUse use;
            use.file = file;
            use.name = item.getString("resourceName").value_or(file.stem().string());
            if (LibraryResolver::isReference(path))
            {
                use.sourceCatalog = source.snapshot();
                use.idPath = path.substr(9);
            }
            uses.push_back(std::move(use));
        }
    }
    const auto plan = session.planPrefab(uses);
    for (size_t i = 0; i < records.models.size(); ++i)
    {
        auto& object = records.models[i]->objectValue();
        object["type"] = json::JSON("DrawableInstance");
        object["path"] = json::JSON("@library/" + plan.modelIdPaths()[i]);
    }
    for (const auto& font : records.fonts)
    {
        const json::ObjectReader record(font);
        const auto existing = record.getArray("notices");
        if (existing && existing->size())
        {
            continue;
        }
        auto notices = json::JSON(json::JsonList{});
        const auto folder = (base / *record.getString("path")).parent_path();
        for (const auto* name : {"OFL.txt", "LICENSE", "LICENSE.txt", "README.md", "COPYING", "NOTICE", "NOTICE.txt"})
        {
            if (fs::is_regular_file(folder / name))
            {
                auto notice = json::JSON((folder / name).generic_string());
                notices->listValue().push_back(notice);
                records.file(notice);
            }
        }
        font->objectValue()["notices"] = notices;
    }
    std::map<fs::path, fs::path> destinations;
    for (const auto& value : records.files)
    {
        const auto file = fs::absolute(base / value->stringValue()).lexically_normal();
        auto [it, added] = destinations.try_emplace(file);
        if (added)
        {
            it->second = fs::path("assets") / (std::to_string(destinations.size()) + file.extension().string());
            prefab.sidecars.emplace(it->second, file);
        }
        value->setValue(it->second.generic_string());
    }
    return session.importPrefab(parent, plan, prefab);
}

std::shared_ptr<json::JsonNode> LibraryPrefab::readDocument(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open prefab: " + file.string());
    }
    std::string bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (input.bad())
    {
        throw std::runtime_error("Cannot read prefab: " + file.string());
    }
    return json::detail::StrictJsonParser(bytes).parse();
}

LibraryEditResult LibraryPrefab::importFile(LibraryEditSession& session, const std::optional<lib::NodeHandle>& parent,
    const fs::path& file, const LibraryResolver& source, const std::string& name)
{
    const auto base = fs::absolute(file).lexically_normal().parent_path();
    return detail::convertPrefab(session, parent, {name, readDocument(file), {}}, base, source, {});
}

std::shared_ptr<scene::Node> LibraryPrefab::instantiate(const LibraryResolver& catalog, const std::string& idPath,
    std::shared_ptr<draw::DrawableCache> cache, scene::SceneProgressCallback progress, Value parsed)
{
    const auto file = catalog.prefabFile(idPath);
    auto data = parsed ? json::detail::StrictJsonParser(parsed->serialize()).parse() : readDocument(file);
    const Records records(data);
    for (const auto& model : records.models)
    {
        (void)catalog.modelFile(linkedId(model));
    }
    const auto folder = file.parent_path();
    const auto root = fs::canonical(detail::resourceDirectory(catalog.snapshot()->path()));
    for (const auto& value : records.files)
    {
        const fs::path relative = value->stringValue();
        if (relative.has_root_path() || !fs::is_regular_file(folder / relative) ||
            !lib::detail::insideDirectory(root, fs::canonical(folder / relative)))
        {
            throw std::invalid_argument("Unavailable or external prefab asset: " + relative.string());
        }
    }
    const auto nodes = json::ObjectReader(data).getArray("scene").value();
    scene::SceneLoadProgress loading;
    loading.total = detail::checkEditableNodes(nodes);
    loading.callback = std::move(progress);
    auto detached = json::JSON(json::JsonObject{{"scene", detail::importNodeRecords(nodes)}});
    auto loaded = scene::Scene::deserialize(detached, folder, catalog);
    auto wrapper = loaded->releaseSceneRoot();
    checkExpanded(*wrapper, nodes);
    auto result = wrapper;
    if (wrapper->children().size() == 1)
    {
        result = wrapper->children().front();
        wrapper->removeChild(result);
    }
    if (cache)
    {
        result->setDrawableCacheContext(cache);
        loaded->setSceneRoot(result);
        result->loadResources(cache->engine(), &loading);
        checkLoaded(*result);
        loaded->releaseSceneRoot();
    }
    return result;
}

}
