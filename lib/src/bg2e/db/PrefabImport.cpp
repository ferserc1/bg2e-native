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

#include <bg2e/db/detail/PrefabOperation.hpp>
#include "PrefabImport.hpp"
#include "PrefabPaths.hpp"

#include <bg2e/base/Log.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/utils/MaterialSerializer.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <set>
#include <unordered_map>
#include <utility>

namespace bg2e::db {
namespace detail {

void prefabWarning(std::vector<std::string>* warnings, const std::string& message)
{
    if (warnings)
    {
        warnings->push_back(message);
    }
    bg2e_log_warning << message << bg2e_log_end;
}

void discardPrefabComponent(const std::shared_ptr<scene::Component>& component, std::vector<std::string>* warnings)
{
    if (auto* node = component->ownerNode())
    {
        const auto failure = tryPrefabComponent([&]() -> std::string
        {
            node->removeComponent(component);
            return {};
        });
        if (!failure.empty())
        {
            prefabWarning(warnings, "Cannot detach component from " + node->name() + ": " + failure);
        }
    }
}

namespace {
namespace fs = std::filesystem;
using Object = json::ObjectReader;

bool matrix(const Object& record, glm::mat4& result)
{
    const auto value = record.getGlmMat4("transform");
    if (!value)
    {
        return false;
    }
    for (int col = 0; col < 4; ++col)
    {
        for (int row = 0; row < 4; ++row)
        {
            if (!std::isfinite((*value)[col][row]))
            {
                return false;
            }
        }
        if ((*value)[col][3] != (col == 3 ? 1.f : 0.f))
        {
            return false;
        }
    }
    result = *value;
    return true;
}

struct Preparation {
    PreparedPrefab& data;
    std::string& error;
    const GeometryProgress& progress;
    const scene::SceneProgressCallback& notify;
    size_t count;
    std::vector<std::string>* warnings;
    PrefabReadMode mode;
    bool cancelled = false;
    std::set<fs::path> checked;
    std::string label;

    bool fail(const std::string& message)
    {
        error = label + ": " + message;
        return false;
    }

    template<class Check>
    bool attempt(Check check)
    {
        try
        {
            if (check())
            {
                return true;
            }
        }
        catch (const std::exception& e)
        {
            fail(e.what());
        }
        catch (...)
        {
            fail("Unsupported record");
        }
        if (mode == PrefabReadMode::Import && !cancelled)
        {
            prefabWarning(warnings, "Skipped " + error);
            error.clear();
        }
        return false;
    }

    bool file(const std::string& text, bool outputDirectory = false)
    {
        const fs::path relative(text);
        if (!portablePrefabPath(relative) || relative.generic_string() != text || prefabModelFile(relative))
        {
            return fail("Unsafe package path " + text);
        }
        if (!outputDirectory && checked.contains(relative))
        {
            return true;
        }
        std::error_code ec;
        if (progress && !progress(0, "file", checked.size(), 0))
        {
            cancelled = true;
            return fail("Prefab loading cancelled");
        }
        auto path = data.base;
        for (const auto& part : relative)
        {
            path /= part;
            const auto status = fs::symlink_status(path, ec);
            if (outputDirectory && ec == std::errc::no_such_file_or_directory)
            {
                return true;
            }
            if (ec || fs::is_symlink(status))
            {
                return fail("Missing or linked dependency " + text);
            }
        }
        if (outputDirectory)
        {
            return fs::is_directory(path, ec) || fail("Invalid output directory " + text);
        }
        if (!fs::is_regular_file(path, ec) || !fs::file_size(path, ec) || ec)
        {
            return fail("Invalid dependency " + text);
        }
        checked.insert(relative);
        return true;
    }

    bool textures(const Object& material, bool patch = false)
    {
        for (auto key : {"albedoTexture", "metalnessTexture", "roughnessTexture", "normalTexture",
            "ambientOcclussion", "lightEmissionTexture"})
        {
            if (material.isNullOrUndefined(key) || (patch && material.getString(key).value_or("").empty()))
            {
                continue;
            }
            if (!file(material.getString(key).value_or("")))
            {
                return false;
            }
        }
        return true;
    }

    bool fullMaterial(const Object& material)
    {
        if (!material.isString("name") || !material.isString("groupName") ||
            !(material.isVec3("albedo") || material.isVec4("albedo")) ||
            !material.isColor("fresnelTint") || !material.isColor("sheenColor"))
        {
            return false;
        }
        for (auto key : {"isTransparent", "doubleSided", "isSolid", "visible", "isUnlit",
            "metalnessInvert", "roughnessInvert", "lightEmissionInvert"})
        {
            if (!material.isBool(key))
            {
                return false;
            }
        }
        for (auto key : {"refractionFactor", "alphaCutoff", "metalness", "roughness", "sheenIntensity", "lightEmission"})
        {
            if (!material.isNumber(key))
            {
                return false;
            }
        }
        for (const std::string slot : {"albedo", "metalness", "roughness", "normal", "ambientOcclussion", "lightEmission"})
        {
            const auto key = slot == "ambientOcclussion" ? slot : slot + "Texture";
            if (!material.isVec2(slot + "Scale") || material.getInteger<unsigned>(slot + "UV").value_or(2) > 1 ||
                (slot != "albedo" && slot != "normal" && material.getInteger<unsigned>(slot + "Channel").value_or(4) > 3))
            {
                return false;
            }
            if (material.isNull(key))
            {
                continue;
            }
            const auto settings = material.getObject(key + "Settings");
            if (!material.isString(key) || !settings || !settings->isBool("mipmaps") ||
                !settings->isNumber("minLod") || !settings->isNumber("maxLod") || !settings->isNumber("bias") ||
                settings->getInteger<unsigned>("mag").value_or(2) > 1 ||
                settings->getInteger<unsigned>("min").value_or(2) > 1 ||
                settings->getInteger<unsigned>("u").value_or(4) > 3 ||
                settings->getInteger<unsigned>("v").value_or(4) > 3 ||
                settings->getInteger<unsigned>("w").value_or(4) > 3)
            {
                return false;
            }
            const auto color = settings->getInteger<unsigned>("color");
            if (color != 1 && color != 2)
            {
                return false;
            }
        }
        const auto textureMode = material.getString("indirectTextureMode");
        return textureMode == "ao" || textureMode == "bakedAO" || textureMode == "bakedGI";
    }

    bool appearance(const Object& record, PrefabAppearance& result, const PrefabAppearance* defaults)
    {
        const auto parts = record.getArray("submeshes");
        const auto key = defaults ? "resourceName" : "name";
        if (!parts || !parts->size() || (!record.isUndefined("rayTracingEnabled") && !record.isBool("rayTracingEnabled")) ||
            (!record.isString(key) && !(defaults && record.isUndefined(key))))
        {
            return fail("Invalid drawable metadata");
        }
        result.name = record.getString(key).value_or(defaults ? defaults->name : "");
        result.tracing = record.getBool("rayTracingEnabled").value_or(!defaults || defaults->tracing);
        if (defaults && record.isUndefined("transform"))
        {
            result.transform = defaults->transform;
        }
        else if (!matrix(record, result.transform))
        {
            return fail("Invalid drawable transform");
        }
        for (size_t i = 0; i < parts->size(); ++i)
        {
            const auto part = parts->getObject(i);
            auto& out = result.parts.emplace_back();
            if (!part || !part->isString("name") || !part->isString("groupName") || !part->isBool("visible") ||
                !matrix(*part, out.transform) || (defaults && !part->isUndefined("buffers")))
            {
                return fail("Invalid submesh " + std::to_string(i));
            }
            out.name = *part->getString("name");
            out.groupName = *part->getString("groupName");
            out.visible = *part->getBool("visible");
            const auto material = part->getObject("material");
            if (material && !textures(*material))
            {
                return false;
            }
            if (!material || !fullMaterial(*material) || !utils::MaterialSerializer().deserializeMaterial(
                material->node()->serialize(), data.base, out.material))
            {
                return fail("Invalid material on submesh " + std::to_string(i));
            }
        }
        return true;
    }

    bool resource(const std::string& id, const Object& record)
    {
        label = "Drawable " + id;
        if (id.empty() || !record.isUndefined("path"))
        {
            return fail("Expected a nonempty local ID and embedded geometry");
        }
        auto& item = data.resources[id];
        if (!appearance(record, item.original, nullptr))
        {
            return false;
        }
        const auto status = decodePrefabGeometry(id, record.getArray("submeshes")->node()->listValue(),
            *item.mesh, error, geometryRange(notify, progress, data.resources.size() - 1, count,
                item.original.parts.size(), false));
        if (status == GeometryResult::Cancelled)
        {
            cancelled = true;
            return fail("Geometry decoding cancelled");
        }
        return status == GeometryResult::Success;
    }

    bool placement(const Object& item, bool owner)
    {
        const auto id = item.getString("drawableId").value_or("");
        const auto found = data.resources.find(id);
        const auto parts = item.getArray("submeshes");
        if (found == data.resources.end() || !item.isUndefined("path") || !parts ||
            parts->size() != found->second.original.parts.size() ||
            (!item.isUndefined("priority") && !item.getInteger<uint32_t>("priority")))
        {
            return fail("Invalid drawable reference or placement for " + id);
        }
        auto& resource = found->second;
        if (owner)
        {
            if (resource.owner)
            {
                return fail("Duplicate Drawable owner for " + id);
            }
            PrefabAppearance ownerAppearance;
            if (!appearance(item, ownerAppearance, &resource.original))
            {
                return false;
            }
            resource.owner = std::move(ownerAppearance);
            return true;
        }
        if (!item.isUndefined("transform") || !item.isUndefined("resourceName"))
        {
            return fail("Owner fields on an instance of " + id);
        }
        for (size_t i = 0; i < parts->size(); ++i)
        {
            const auto part = parts->getObject(i);
            if (!part || !part->isUndefined("buffers"))
            {
                return fail("Invalid instance submesh " + std::to_string(i));
            }
            if (const auto material = part->getObject("material"); material && !textures(*material, true))
            {
                return false;
            }
        }
        return true;
    }

    bool dependencies(const Object& record, const std::string& type)
    {
        if (type == "Drawable" || type == "DrawableInstance")
        {
            return placement(record, type == "Drawable");
        }
        if (type == "Text")
        {
            const auto material = record.getObject("material");
            return !material || textures(*material);
        }
        if (type == "PrimitiveDrawable")
        {
            const auto parts = record.getArray("submeshes");
            if (parts)
            {
                for (const auto& part : parts->node()->listValue())
                {
                    if (const auto material = Object(part).getObject("material"); material && !textures(*material))
                    {
                        return false;
                    }
                }
            }
        }
        if (type == "Environment")
        {
            for (auto key : {"equirectangularTexture", "environmentImage"})
            {
                const auto path = record.getString(key);
                if (path && !path->empty() && !file(*path))
                {
                    return false;
                }
            }
        }
        if (type == "EnvironmentCapture")
        {
            const auto path = record.getString("directory");
            return !path || path->empty() || file(*path, true);
        }
        if (type == "TextFonts")
        {
            const auto fonts = record.getArray("fonts");
            if (!fonts)
            {
                return fail("Expected a font list");
            }
            for (const auto& value : fonts->node()->listValue())
            {
                const Object font(value);
                if (!file(font.getString("path").value_or("")))
                {
                    return false;
                }
                if (const auto notices = font.getArray("notices"))
                {
                    for (size_t i = 0; i < notices->size(); ++i)
                    {
                        if (!file(notices->getString(i).value_or("")))
                        {
                            return false;
                        }
                    }
                }
                else if (!font.isUndefined("notices"))
                {
                    return fail("Invalid font notices");
                }
            }
        }
        return true;
    }

    bool node(const Object& record)
    {
        if (progress && !progress(0, "nodes", data.nodeCount, 0))
        {
            return fail("Prefab loading cancelled");
        }
        const auto id = record.getString("id").value_or("");
        const auto name = "Node " + record.getString("name").value_or(id);
        label = name;
        if (++data.nodeCount > std::numeric_limits<int>::max())
        {
            return fail("Too many prefab nodes");
        }
        const auto components = record.getArray("components");
        const auto children = record.getArray("children");
        const bool unique = !id.empty() && data.savedIds.emplace(id, record.getNode("id")).second;
        if (record.getString("type") != "Node" || !unique || !record.isString("name") ||
            !record.isBool("enabled") || !record.isBool("steady") || !components || !children)
        {
            if (mode == PrefabReadMode::Audit)
            {
                return fail("Incomplete node or duplicate ID");
            }
            prefabWarning(warnings, name + ": restoring available fields as a generic node");
            if (!unique)
            {
                record.node()->objectValue().erase("id");
            }
        }
        if (components)
        {
            std::set<std::string> seen;
            auto& list = components->node()->listValue();
            for (auto& value : list)
            {
                const auto type = value->isObject() ? Object(value).getString("type").value_or("") : "";
                label = name + " component " + type;
                if (!attempt([&]()
                    {
                        if (type.empty() || (seen.contains(type) &&
                            (mode == PrefabReadMode::Audit || type == "Drawable" || type == "DrawableInstance")))
                        {
                            return fail("Missing or duplicate component type");
                        }
                        return dependencies(Object(value), type);
                    }))
                {
                    if (mode == PrefabReadMode::Audit || cancelled)
                    {
                        return false;
                    }
                    value.reset();
                    continue;
                }
                seen.insert(type);
            }
            std::erase(list, nullptr);
        }
        if (children)
        {
            auto& list = children->node()->listValue();
            for (auto& child : list)
            {
                if (!child->isObject())
                {
                    if (mode == PrefabReadMode::Audit)
                    {
                        return fail("Invalid child node");
                    }
                    prefabWarning(warnings, name + ": skipped invalid child node");
                    child.reset();
                    continue;
                }
                if (!node(Object(child)))
                {
                    return false;
                }
            }
            std::erase(list, nullptr);
        }
        return true;
    }
};
}

bool preparePrefab(const std::filesystem::path& selection, PreparedPrefab& output,
    std::string& error, const GeometryProgress& progress, const scene::SceneProgressCallback& notify,
    std::vector<std::string>* warnings, PrefabReadMode mode)
try
{
    const auto path = resolvePrefabLoadPath(selection, error);
    if (path.empty())
    {
        return false;
    }
    const auto document = mode == PrefabReadMode::Import
        ? readPrefabForImport(path, error) : readPrefabDocument(path, error);
    if (!document)
    {
        return false;
    }
    const json::ObjectReader reader(document);
    PreparedPrefab candidate;
    candidate.base = path.parent_path();
    candidate.tree = reader.getArray("scene")->getNode(0);
    const auto index = reader.getObject("drawables");
    Preparation check{candidate, error, progress, notify, index->size(), warnings, mode, false, {}, {}};
    for (const auto& [id, resource] : index->node()->objectValue())
    {
        if (!check.attempt([&]()
            {
                return check.resource(id, json::ObjectReader(resource));
            }))
        {
            if (mode == PrefabReadMode::Audit || check.cancelled)
            {
                return false;
            }
            candidate.resources.erase(id);
        }
    }
    if (!check.node(json::ObjectReader(candidate.tree)))
    {
        return false;
    }
    output = std::move(candidate);
    return true;
}
catch (const std::exception& e)
{
    error = e.what();
    return false;
}
catch (...)
{
    error = "Cannot prepare prefab resources";
    return false;
}

void PrefabRoot::restorePrefabNode(scene::Node& node, const std::shared_ptr<json::JsonNode>& record,
    scene::SceneLoadProgress* progress, const Factory& create, PrefabRoot* portable, std::vector<std::string>* warnings)
{
    // Portable IDs were remapped up front. Legacy insertions have fresh IDs.
    std::unordered_map<std::string, scene::Node*> references;
    std::set<std::string> seen;
    node.restoreNode(record, progress, references, [&](const auto& value, const std::string& label)
        -> std::shared_ptr<scene::Component>
    {
        const json::ObjectReader item(value);
        const auto type = item.getString("type").value_or("");
        const auto id = item.getString("drawableId").value_or("");
        std::shared_ptr<scene::Component> component;
        const auto failure = tryPrefabComponent([&]() -> std::string
        {
            if (type.empty() || !scene::ComponentFactoryRegistry::get().contains(type))
            {
                return "Unregistered component";
            }
            if (seen.contains(type))
            {
                return "Duplicate component";
            }
            std::string reason;
            component = create(value, label, reason);
            if (!component)
            {
                return reason.empty() ? "Factory returned no component" : reason;
            }
            // Attachment hooks can fail independently of deserialization.
            node.addComponentImpl(component, true);
            if (component->ownerNode() != &node)
            {
                return "Incompatible placement";
            }
            if (portable && (type == "Drawable" || type == "DrawableInstance"))
            {
                portable->placements.push_back({id, component});
            }
            seen.insert(type);
            return {};
        });
        if (!failure.empty())
        {
            prefabWarning(warnings, "Skipped " + type + " on " + label + ": " + failure);
            if (portable && type == "Drawable" && portable->resources.contains(id) && !seen.contains(type))
            {
                portable->resources.at(id).owner.reset();
            }
            if (component && component->ownerNode() == &node)
            {
                discardPrefabComponent(component, warnings);
            }
        }
        // Already attached inside the guard.
        return {};
    });
}

PrefabSteps PrefabRoot::restore(PreparedPrefab& input, std::string& error, scene::SceneLoadProgress* progress,
    std::vector<std::string>* warnings)
{
    error.clear();
    base = std::move(input.base);
    resources = std::move(input.resources);
    // Assign the whole namespace before dispatching even the first component.
    // Forward links and self references must see the final node identities.
    size_t assigned = 0;
    for (const auto& [id, field] : input.savedIds)
    {
        const auto fresh = newIdentifier();
        nodeIds.emplace(id, fresh);
        field->setValue(fresh);
        if (++assigned % 256 == 0)
        {
            co_yield 0;
        }
    }
    input.savedIds.clear();
    const auto remap = [&](const std::shared_ptr<json::JsonNode>& field)
    {
        if (!field || field->isNull())
        {
            return true;
        }
        const auto found = field->isString() ? nodeIds.find(field->stringValue()) : nodeIds.end();
        if (found == nodeIds.end())
        {
            return false;
        }
        field->setValue(found->second);
        return true;
    };
    const db::LibraryResolver resolver(nullptr, base);
    auto& registry = scene::ComponentFactoryRegistry::get();
    const Factory create = [&](const std::shared_ptr<json::JsonNode>& record, const std::string& label, std::string& reason)
        -> std::shared_ptr<scene::Component>
    {
        const json::ObjectReader item(record);
        const auto type = item.getString("type").value_or("");
        for (auto key : {"nodeId", "targetNodeId", "sourceNodeId"})
        {
            if (!remap(item.getNode(key)))
            {
                reason = "unresolved " + type + "." + key;
                return {};
            }
        }
        if (!item.isNullOrUndefined("nodeIds"))
        {
            const auto links = item.getArray("nodeIds");
            if (!links || !std::all_of(links->node()->listValue().begin(), links->node()->listValue().end(), remap))
            {
                reason = "invalid references in " + type + ".nodeIds";
                return {};
            }
        }
        if ((!item.isUndefined("priority") && !item.getInteger<uint32_t>("priority")) ||
            (type == "Transform" && !item.isUndefined("transformMatrix") && !item.isMat4("transformMatrix")))
        {
            reason = "invalid component fields for " + type;
            return {};
        }
        if (type != "Drawable" && type != "DrawableInstance")
        {
            return std::shared_ptr<scene::Component>(registry.create(record, base, resolver, label));
        }
        const auto id = item.getString("drawableId").value_or("");
        const auto resource = resources.find(id);
        std::shared_ptr<scene::Component> component(registry.createDefault(type));
        if (!component || component->ownerNode() || component->typeName() != type ||
            resource == resources.end())
        {
            reason = "cannot create " + type + " for " + id;
            return {};
        }
        component->setPriority(item.getInteger<uint32_t>("priority").value_or(0));
        if (type == "DrawableInstance")
        {
            auto* instance = dynamic_cast<scene::DrawableInstanceComponent*>(component.get());
            if (!instance)
            {
                reason = "invalid instance factory";
                return {};
            }
            // Defer the sparse overlay until bindResource has the original
            // material, sampler settings and combined submesh transforms.
            instance->_appearanceBase = base;
            instance->_pendingAppearance = record;
            instance->_tracing = item.getBool("rayTracingEnabled").value_or(resource->second.original.tracing);
            if (!item.isBool("rayTracingEnabled"))
            {
                record->objectValue()["rayTracingEnabled"] = json::JSON(instance->_tracing);
            }
        }
        else if (!dynamic_cast<scene::DrawableComponent*>(component.get()))
        {
            reason = "invalid drawable factory";
            return {};
        }
        return component;
    };
    struct Visit {
        std::shared_ptr<scene::Node> node;
        std::shared_ptr<json::JsonNode> record;
        scene::Node* parent;
        size_t next = 0;
    };
    std::vector<Visit> stack{{shared_from_this(), input.tree, nullptr}};
    while (!stack.empty())
    {
        auto& current = stack.back();
        if (current.next == 0)
        {
            restorePrefabNode(*current.node, current.record, progress, create, this, warnings);
            co_yield 0;
        }
        const auto children = json::ObjectReader(current.record).getArray("children");
        if (children && current.next < children->size())
        {
            stack.push_back({std::make_shared<scene::Node>(), children->getNode(current.next++), current.node.get()});
        }
        else
        {
            if (current.parent)
            {
                current.parent->addChild(current.node);
            }
            stack.pop_back();
        }
    }
    std::erase_if(placements, [&](const Placement& placement)
    {
        const auto component = placement.component.lock();
        if (component && component->ownerNode())
        {
            return false;
        }
        prefabWarning(warnings, "Skipped detached placement for " + placement.drawableId);
        return true;
    });
    input.tree.reset();
    co_return true;
}

std::shared_ptr<PrefabRoot> constructPrefab(PreparedPrefab&& input, std::string& error,
    scene::SceneLoadProgress* progress)
try
{
    error.clear();
    if (!input.tree || !input.nodeCount)
    {
        error = "Missing prepared prefab tree";
        return {};
    }
    auto root = std::make_shared<PrefabRoot>();
    if (!root->restore(input, error, progress).finish())
    {
        if (error.empty())
        {
            error = "Cannot restore prefab nodes";
        }
        return {};
    }
    return root;
}
catch (const std::exception& e)
{
    error = e.what();
    return {};
}
catch (...)
{
    error = "Cannot construct prefab subtree";
    return {};
}

}

namespace {

std::shared_ptr<scene::Node> loadTree(const std::filesystem::path& selection, draw::Engine* engine,
    scene::SceneProgressCallback progress, std::shared_ptr<draw::DrawableCache> cache) noexcept
try
{
    detail::PrefabOperation operation(selection, engine, std::move(cache), std::move(progress));
    if (operation.finish())
    {
        return operation.candidate();
    }
    const auto& error = operation.report().error;
    bg2e_log_warning << "Cannot load prefab " << selection.string() << ": " << error << bg2e_log_end;
    return {};
}
catch (const std::exception& e)
{
    bg2e_log_warning << "Cannot load prefab: " << e.what() << bg2e_log_end;
    return {};
}
catch (...)
{
    bg2e_log_warning << "Cannot load prefab" << bg2e_log_end;
    return {};
}

}

std::shared_ptr<scene::Node> loadPrefab(const std::filesystem::path& selection,
    scene::SceneProgressCallback progress) noexcept
{
    return loadTree(selection, nullptr, std::move(progress), {});
}

std::shared_ptr<scene::Node> loadPrefab(const std::filesystem::path& selection, draw::Engine& engine,
    scene::SceneProgressCallback progress, std::shared_ptr<draw::DrawableCache> cache) noexcept
{
    return loadTree(selection, &engine, std::move(progress), std::move(cache));
}

}
