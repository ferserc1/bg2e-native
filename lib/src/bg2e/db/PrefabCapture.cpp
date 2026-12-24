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

#include "PrefabCapture.hpp"
#include "../scene/InstanceAppearance.hpp"
#include "../draw/DrawableCaptureState.hpp"

#include <bg2e/draw/DrawableCache.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/utils/utils.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace bg2e::db::detail {
namespace {

using namespace json;
using Material = base::MaterialAttributes;
using Texture = std::shared_ptr<base::Texture>;
using Part = draw::Drawable::SubmeshAttributes;
using Record = std::shared_ptr<JsonNode>;

struct Resource {
    std::string id;
    draw::DrawableResourceHandle handle;
    draw::DrawableUsageLease lease;
    std::shared_ptr<const draw::Drawable> geometry;
    uint64_t version = 0;
    scene::DrawableComponent* owner = nullptr;
    std::vector<scene::DrawableInstanceComponent*> instances;
};

bool affine(const glm::mat4& matrix)
{
    for (int col = 0; col < 4; ++col)
    {
        for (int row = 0; row < 4; ++row)
        {
            if (!std::isfinite(matrix[col][row]))
            {
                return false;
            }
        }
        if (matrix[col][3] != (col == 3 ? 1.0f : 0.0f))
        {
            return false;
        }
    }
    return true;
}

class Capture {
  public:
    Capture(draw::Engine& engine, SceneSaveReport& report)
        : engine(engine), report(report)
    {
    }

    PrefabSteps run(scene::Node& root, const std::filesystem::path& directory, PrefabSnapshot& output,
        const scene::SceneProgressCallback& progress)
    {
        snapshot.base = std::filesystem::absolute(directory).lexically_normal();
        struct Visit {
            scene::Node* node;
            size_t parent;
            Record record;
        };
        std::vector<Visit> nodes{{&root, 0, {}}};
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            auto* node = nodes[i].node;
            if (i % 32 == 0)
            {
                if (progress)
                {
                    progress("Collect " + node->name(), 0, 1000);
                }
                co_yield 0;
            }
            if (!collect(*node))
            {
                co_return false;
            }
            for (const auto& child : node->children())
            {
                nodes.push_back({child.get(), i, {}});
            }
        }
        JsonObject index;
        size_t ordinal = 0;
        for (auto& resource : resources)
        {
            if (progress)
            {
                progress("Capture " + resource.id, 100 + int(600.0 * ordinal / resources.size()), 1000);
            }
            co_yield 0;
            auto mesh = resource.geometry->mesh();
            if (!mesh)
            {
                co_return fail(resource.id + ": missing mesh");
            }
            auto& copy = snapshot.meshes[resource.id];
            copy.submeshes = mesh->submeshes;
            copy.vertices.reserve(mesh->vertices.size());
            copy.indices.reserve(mesh->indices.size());
            while (copy.vertices.size() < mesh->vertices.size() || copy.indices.size() < mesh->indices.size())
            {
                if (resource.geometry->geometryVersion() != resource.version)
                {
                    co_return fail(resource.id + ": mesh changed during capture");
                }
                const auto append = [](const auto& from, auto& to, size_t count)
                {
                    const auto end = std::min(from.size(), to.size() + count);
                    to.insert(to.end(), from.begin() + to.size(), from.begin() + end);
                };
                append(mesh->vertices, copy.vertices, 65536);
                append(mesh->indices, copy.indices, 262144);
                if (progress)
                {
                    const double fraction = double(copy.vertices.size() + copy.indices.size()) /
                        (mesh->vertices.size() + mesh->indices.size());
                    progress("Copy " + resource.id, 100 + int(600.0 * (ordinal + fraction) / resources.size()), 1000);
                }
                co_yield 0;
            }
            ++ordinal;
            if (!captureResource(resource, index))
            {
                co_return false;
            }
        }
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            auto& visit = nodes[i];
            if (progress)
            {
                progress("Serialize " + visit.node->name(), 700 + int(300.0 * i / nodes.size()), 1000);
            }
            co_yield 0;
            visit.record = prefabNode(*visit.node, snapshot.base, records,
                [&](const auto& source, const auto& live, uint32_t first)
                {
                    return pendingMaterial(source, live, first);
                }, report);
            if (!visit.record)
            {
                co_return false;
            }
            if (i)
            {
                nodes[visit.parent].record->objectValue().at("children")->listValue().push_back(visit.record);
            }
        }
        const auto& tree = nodes.front().record;
        for (const auto& resource : resources)
        {
            if (resource.geometry->geometryVersion() != resource.version ||
                (!resource.handle.identifier().empty() && (!resource.lease.valid() ||
                    resource.handle.geometryRevision() != resource.lease.geometryRevision())) ||
                (resource.owner && resource.owner->drawable() != resource.geometry))
            {
                co_return fail(resource.id + ": geometry changed during prefab capture");
            }
        }
        snapshot.document = JSON(JsonObject{{"fileType", JSON("bg2e::prefab")},
            {"version", JSON(JsonObject{{"major", JSON(1)}, {"minor", JSON(0)}, {"rev", JSON(0)}})},
            {"drawables", JSON(std::move(index))}, {"scene", JSON(JsonList{tree})}});
        output = std::move(snapshot);
        co_return true;
    }

  private:
    draw::Engine& engine;
    SceneSaveReport& report;
    PrefabSnapshot snapshot;
    PrefabRecords records;
    std::set<std::string> nodeIds;
    std::vector<Resource> resources;
    std::map<std::pair<uint64_t, std::string>, size_t> cached;
    std::map<std::filesystem::path, std::string> files;
    std::map<const void*, std::string> generated;
    const std::string prefix = ".prefab-" + utils::uniqueId() + "/";

    bool fail(std::string message)
    {
        report.error = std::move(message);
        return false;
    }

    bool collect(scene::Node& node)
    {
        if (node.identifier().empty() || !nodeIds.insert(node.identifier()).second)
        {
            return fail("Missing or repeated prefab node ID on " + node.name());
        }
        for (const auto& [type, component] : node.components())
        {
            if (component->ignoreSerialization())
            {
                continue;
            }
            auto* owner = dynamic_cast<scene::DrawableComponent*>(component.get());
            auto* instance = dynamic_cast<scene::DrawableInstanceComponent*>(component.get());
            if (!instance && (!owner || !owner->isSceneGeometry() || !owner->requiresBg2Export()))
            {
                continue;
            }
            const auto handle = owner ? owner->resourceHandle() : instance->resourceHandle();
            const auto cache = handle.context();
            size_t slot = resources.size();
            if (cache)
            {
                if (&cache->engine() != &engine || !handle.valid())
                {
                    return fail(node.name() + ": invalid prefab resource context");
                }
                slot = cached.try_emplace(std::make_pair(cache->scopeIdentity(), handle.identifier()), slot).first->second;
            }
            else if (!owner || !handle.identifier().empty())
            {
                return fail(node.name() + ": missing prefab resource");
            }
            if (slot == resources.size())
            {
                auto& resource = resources.emplace_back();
                resource.id = "mesh-" + std::to_string(slot + 1);
                resource.handle = handle;
                if (cache)
                {
                    auto use = cache->retain(handle, draw::DrawableUse::Job, "portable-prefab:" + resource.id);
                    if (!use)
                    {
                        return fail(node.name() + ": " + use.diagnostic.message);
                    }
                    resource.lease = std::move(use.lease);
                    resource.geometry = resource.lease.snapshot();
                }
                else
                {
                    resource.geometry = owner->drawable();
                }
                if (!resource.geometry || !resource.geometry->mesh() ||
                    (resource.geometry->engine() && resource.geometry->engine() != &engine))
                {
                    return fail(node.name() + ": missing or foreign mesh");
                }
                resource.version = resource.geometry->geometryVersion();
            }
            auto& resource = resources[slot];
            if (owner)
            {
                if (resource.owner || owner->drawable() != resource.geometry)
                {
                    return fail(node.name() + ": ambiguous prefab owner");
                }
                resource.owner = owner;
            }
            else
            {
                if (!instance->resourcesLoaded() || instance->submeshesCount() != resource.geometry->submeshesCount())
                {
                    return fail(node.name() + ": prepare the current instance revision before capture");
                }
                resource.instances.push_back(instance);
            }
        }
        return true;
    }

    // Only the copied settings receive pending paths. Identical source keys
    // let the normal instance patcher distinguish sampler edits from replacements.
    Material pendingMaterial(const Material& source, const std::shared_ptr<draw::MaterialBase>& live,
        uint32_t first = 0)
    {
        static constexpr Texture (Material::*get[])() const = {&Material::albedoTexture,
            &Material::metalnessTexture, &Material::roughnessTexture, &Material::normalTexture,
            &Material::aoTexture, &Material::lightEmissionTexture};
        static constexpr void (Material::*set[])(Texture) = {&Material::setAlbedoTexture,
            &Material::setMetalnessTexture, &Material::setRoughnessTexture, &Material::setNormalTexture,
            &Material::setAoTexture, &Material::setLightEmissionTexture};
        auto result = source;
        for (uint32_t slot = first; slot < 6; ++slot)
        {
            const auto image = (source.*get[slot])();
            if (!image || image->ignoreSerialization())
            {
                (result.*set[slot])(nullptr);
                continue;
            }
            const bool file = image->type() == base::Texture::TypeFilesystem && !image->imageFilePath().empty();
            const void* identity = image->proceduralTextureGenerator();
            std::shared_ptr<gpu::Image> pixels;
            if (!file && !identity && live && live->engine() == &engine && live->texturesUpdated())
            {
                const auto settings = (live->materialAttributes().*get[slot])();
                const auto texture = live->texture(static_cast<draw::TextureSlot>(slot));
                if (settings && settings->type() == base::Texture::TypeFilesystem &&
                    settings->imageFilePath().empty() && texture)
                {
                    pixels = texture->imageResource();
                    identity = pixels.get();
                }
            }
            auto& token = file ? files[std::filesystem::absolute(image->imageFilePath()).lexically_normal()]
                               : generated[identity ? identity : image.get()];
            if (token.empty())
            {
                token = prefix + std::to_string(snapshot.images.size());
                snapshot.images.emplace(token, PrefabImage{draw::cloneTextureSettings(*image), std::move(pixels)});
            }
            auto copy = std::make_shared<base::Texture>(*image);
            copy->setImageFilePath((snapshot.base / token).string());
            (result.*set[slot])(std::move(copy));
        }
        return result;
    }

    Record fullPart(const Part& part) const
    {
        return JSON(JsonObject{{"name", JSON(part.name)}, {"groupName", JSON(part.groupName)},
            {"visible", JSON(part.visible)}, {"transform", JSON(part.transform)},
            {"material", scene::detail::fullInstanceMaterial(part.material, snapshot.base)}});
    }

    bool captureResource(const Resource& resource, JsonObject& index)
    {
        const auto& geometry = *resource.geometry;
        const auto count = geometry.submeshesCount();
        if (!count || count != geometry.mesh()->submeshes.size())
        {
            return fail(resource.id + ": incomplete mesh");
        }
        const auto cache = resource.handle.context();
        const auto info = cache ? cache->inspect(resource.handle) : std::nullopt;
        const auto tracing = cache ? draw::detail::DrawableCaptureState::originalTracing(resource.handle) :
            std::optional<bool>(geometry.authoredRayTracingEnabled());
        if (cache && (!tracing || !info || info->geometryRevision != resource.lease.geometryRevision() ||
            !info->originalSubmeshes || info->originalSubmeshes->size() != count))
        {
            return fail(resource.id + ": missing original submesh definitions");
        }
        const auto originalTransform = info ? info->originalTransform : geometry.transform();
        if (!affine(originalTransform) || !affine(geometry.transform()))
        {
            return fail(resource.id + ": invalid drawable transform");
        }
        JsonList originals;
        JsonList ownerParts;
        std::vector<JsonList> instanceParts(resource.instances.size());
        for (uint32_t i = 0; i < count; ++i)
        {
            const auto live = geometry.isLoaded() ? geometry.drawMaterial(i) : nullptr;
            const Part current{geometry.material(i), geometry.localSubmeshTransform(i),
                geometry.submeshName(i), geometry.submeshGroupName(i), geometry.submeshVisibility(i)};
            auto original = info ? info->originalSubmeshes->at(i) : current;
            if (!affine(original.transform) || (resource.owner && !affine(current.transform)))
            {
                return fail(resource.id + ": invalid transform at submesh " + std::to_string(i));
            }
            original.material = pendingMaterial(original.material, live);
            originals.push_back(fullPart(original));
            if (resource.owner)
            {
                auto ownerPart = current;
                ownerPart.material = pendingMaterial(current.material, live);
                ownerParts.push_back(fullPart(ownerPart));
            }
            for (size_t j = 0; j < resource.instances.size(); ++j)
            {
                const auto& instance = *resource.instances[j];
                const auto transform = instance.submeshTransform(i);
                if (!affine(transform))
                {
                    return fail(resource.id + ": invalid instance transform at submesh " + std::to_string(i));
                }
                JsonObject fields;
                if (transform != originalTransform * original.transform)
                {
                    fields["transform"] = JSON(transform);
                }
                if (instance.submeshName(i) != original.name)
                {
                    fields["name"] = JSON(instance.submeshName(i));
                }
                if (instance.submeshGroupName(i) != original.groupName)
                {
                    fields["groupName"] = JSON(instance.submeshGroupName(i));
                }
                if (instance.submeshVisibility(i) != original.visible)
                {
                    fields["visible"] = JSON(instance.submeshVisibility(i));
                }
                const auto material = pendingMaterial(instance.effectiveMaterial(i), instance.drawMaterial(i));
                auto patch = scene::detail::instanceMaterialPatch(material, original.material, snapshot.base, i, {});
                if (!patch->objectValue().empty())
                {
                    fields["material"] = std::move(patch);
                }
                instanceParts[j].push_back(JSON(std::move(fields)));
            }
        }
        const auto& name = info && !info->displayName.empty() ? info->displayName : geometry.name();
        index[resource.id] = JSON(JsonObject{{"name", JSON(name)}, {"transform", JSON(originalTransform)},
            {"rayTracingEnabled", JSON(*tracing)},
            {"submeshes", JSON(std::move(originals))}});
        const auto placement = [&](scene::DrawableRenderComponent& component, bool tracing, JsonList& parts)
        {
            auto record = JSON(JsonObject{{"type", JSON(component.typeName())}, {"priority", JSON(component.priority())},
                {"drawableId", JSON(resource.id)}, {"rayTracingEnabled", JSON(tracing)},
                {"submeshes", JSON(std::move(parts))}});
            records.emplace(&component, record);
            return record;
        };
        if (resource.owner)
        {
            auto owner = placement(*resource.owner, geometry.authoredRayTracingEnabled(), ownerParts);
            owner->objectValue()["resourceName"] = JSON(geometry.name());
            owner->objectValue()["transform"] = JSON(geometry.transform());
        }
        for (size_t j = 0; j < resource.instances.size(); ++j)
        {
            auto& instance = *resource.instances[j];
            placement(instance, instance.authoredRayTracingEnabled(), instanceParts[j]);
        }
        return true;
    }
};

}

PrefabSteps captureBatches(scene::Node& root, draw::Engine& engine, const std::filesystem::path& base,
    PrefabSnapshot& output, SceneSaveReport& report, scene::SceneProgressCallback progress)
{
    report = {};
    Capture capture(engine, report);
    auto steps = capture.run(root, base, output, progress);
    while (steps.advance())
    {
        co_yield 0;
    }
    co_return steps.success();
}

bool capturePrefab(scene::Node& root, draw::Engine& engine, const std::filesystem::path& base,
    PrefabSnapshot& output, SceneSaveReport& report)
try
{
    report = {};
    if (!captureBatches(root, engine, base, output, report, {}).finish())
    {
        if (report.error.empty())
        {
            report.error = "Cannot capture prefab " + root.name();
        }
        return false;
    }
    return true;
}
catch (const std::exception& failure)
{
    report.error = "Cannot capture prefab " + root.name() + ": " + failure.what();
    return false;
}
catch (...)
{
    report.error = "Cannot capture prefab " + root.name();
    return false;
}

GeometryResult encodePrefabSnapshot(PrefabSnapshot& snapshot, std::string& error,
    const GeometryProgress& progress, const scene::SceneProgressCallback& notify)
{
    error.clear();
    const auto index = json::ObjectReader(snapshot.document).getObject("drawables");
    if (!index || index->size() != snapshot.meshes.size())
    {
        error = "Missing captured prefab geometry";
        return GeometryResult::Failed;
    }
    json::JsonObject encoded;
    for (const auto& [id, mesh] : snapshot.meshes)
    {
        const auto resource = index->getObject(id);
        const auto parts = resource ? resource->getArray("submeshes") : std::nullopt;
        if (!parts || parts->size() != mesh.submeshes.size())
        {
            error = id + ": missing captured submeshes";
            return GeometryResult::Failed;
        }
        json::JsonList geometry;
        const auto status = encodePrefabGeometry(id, mesh, geometry, error,
            geometryRange(notify, progress, encoded.size(), snapshot.meshes.size(), parts->size(), true));
        if (status != GeometryResult::Success)
        {
            return status;
        }
        for (size_t i = 0; i < geometry.size(); ++i)
        {
            const auto part = parts->getObject(i);
            if (!part)
            {
                error = id + ": missing submesh " + std::to_string(i);
                return GeometryResult::Failed;
            }
            const auto& fields = part->node()->objectValue();
            geometry[i]->objectValue().insert(fields.begin(), fields.end());
        }
        auto record = resource->node()->objectValue();
        record["submeshes"] = json::JSON(std::move(geometry));
        encoded[id] = json::JSON(std::move(record));
    }
    index->node()->objectValue().swap(encoded);
    return GeometryResult::Success;
}

}
