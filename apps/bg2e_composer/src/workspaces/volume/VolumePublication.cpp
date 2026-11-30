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

#include "VolumePublication.hpp"

#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/MaterialBase.hpp>
#include <bg2e/geobuild/SurfaceVertices.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/Node.hpp>

#include <algorithm>
#include <map>
#include <stdexcept>

namespace bg2e_composer::workspaces::volume {

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;

void check(const draw::DrawableCacheDiagnostic& result)
{
    if (!result.ok())
    {
        throw std::runtime_error(result.message);
    }
}

SurfaceVertices reuseBakedSurface(std::shared_ptr<const LogicalRegions> regions, const SurfaceGroups& previous,
    const draw::Drawable::Mesh& mesh)
{
    // Assembly packs triangles by material, preserving evaluation order
    // within each slot. Recover that order while keeping every baked vertex.
    std::map<std::optional<GroupId>, std::size_t> counts;
    for (const auto region : regions->triangleRegions)
    {
        counts[previous.assignments().at(region)] += 3;
    }
    if (counts.size() != mesh.submeshes.size() || regions->geometry->indices.size() != mesh.indices.size())
    {
        throw std::runtime_error("The baked mesh does not match the published recipe for a material-only edit");
    }
    struct Range {
        std::size_t cursor;
        std::size_t end;
    };
    std::map<std::optional<GroupId>, Range> ranges;
    std::size_t slot = 0;
    for (const auto& [material, count] : counts)
    {
        const auto range = mesh.submeshes.at(slot++);
        if (range.indexCount != count || std::size_t(range.firstIndex) + count > mesh.indices.size())
        {
            throw std::runtime_error("The baked material ranges do not match the published recipe");
        }
        ranges.emplace(material, Range{range.firstIndex, std::size_t(range.firstIndex) + count});
    }

    SurfaceVertices result{regions, mesh.vertices, {}};
    result.indices.reserve(mesh.indices.size());
    for (std::size_t triangle = 0; triangle < regions->triangleRegions.size(); ++triangle)
    {
        const auto region = regions->triangleRegions[triangle];
        auto& range = ranges.at(previous.assignments().at(region));
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            if (range.cursor >= range.end)
            {
                throw std::runtime_error("The baked material range ended before its evaluated triangles");
            }
            const auto index = mesh.indices.at(range.cursor++);
            const auto source = regions->geometry->indices.at(3 * triangle + corner);
            const auto expected = glm::vec3(regions->geometry->positions.at(source));
            const auto actual = mesh.vertices.at(index).position;
            if (!glm::all(glm::lessThanEqual(glm::abs(actual - expected), 1e-6f * glm::max(glm::abs(expected), glm::vec3(1)))))
            {
                throw std::runtime_error("The baked triangle order does not match the published recipe");
            }
            result.indices.push_back(index);
        }
    }
    return result;
}

struct InstanceAppearance {
    scene::DrawableInstanceComponent* component;
    std::vector<draw::Drawable::SubmeshAttributes> slots;
    std::filesystem::path path;
    std::vector<glm::mat4> exportBasis;
};

void captureInstances(scene::Node& node, const draw::DrawableCacheEntryInfo& info,
    std::vector<InstanceAppearance>& snapshots)
{
    if (auto* instance = node.drawableInstance(); instance && instance->resourceHandle() == info.handle)
    {
        if (!instance->resourcesLoaded())
        {
            throw std::runtime_error("Resolve instance materials before saving the volume draft");
        }
        auto& snapshot = snapshots.emplace_back(instance);
        snapshot.path = instance->resourcePath();
        for (uint32_t slot = 0; slot < instance->submeshesCount(); ++slot)
        {
            snapshot.slots.push_back({draw::cloneMaterialAttributes(instance->effectiveMaterial(slot)),
                instance->localSubmeshTransform(slot), instance->submeshName(slot), instance->submeshGroupName(slot),
                instance->submeshVisibility(slot)});
        }
        const auto published = std::ranges::find(info.publishedExports, snapshot.path, &draw::DrawableExportPublication::path);
        if (published != info.publishedExports.end())
        {
            snapshot.exportBasis = published->submeshTransforms;
        }
        else
        {
            for (const auto& slot : *info.originalSubmeshes)
            {
                snapshot.exportBasis.push_back(info.originalTransform * slot.transform);
            }
        }
    }
    for (const auto& child : node.children())
    {
        captureInstances(*child, info, snapshots);
    }
}

class PublicationSnapshot {
  public:
    PublicationSnapshot(scene::Node& target, scene::GeometryBuilderComponent& builder, bool saving)
        : _target(target), _builder(builder)
    {
        if (!saving)
        {
            return;
        }
        _components = target.orderedComponents();
        _otherComponents = _components;
        std::erase_if(_otherComponents, [&](const auto& component)
        {
            return component.get() == &builder || component.get() == target.drawable();
        });
        _definition = builder.serializeReferences({});
        if (auto* owner = target.drawable())
        {
            _owner = owner;
            _drawable = owner->drawable();
            _path = owner->resourcePath();
            _handle = owner->resourceHandle();
            if (const auto cache = _handle.context())
            {
                auto retained = cache->retain(_handle, draw::DrawableUse::History,
                    "volume-save-rollback:" + _handle.identifier());
                check(retained.diagnostic);
                _lease = std::move(retained.lease);
                const auto info = cache->inspect(_handle);
                if (!info)
                {
                    throw std::runtime_error("The published drawable could not be retained for save");
                }
                _exportPath = info->exportPath;
                captureInstances(*target.sceneRoot(), *info, _instances);
            }
        }
    }

    void restore(draw::Engine& engine)
    {
        const auto* current = _target.drawable();
        const auto added = current && current != _owner ? current->resourceHandle() : draw::DrawableResourceHandle{};
        if (_owner && _owner->drawable() != _drawable)
        {
            check(_owner->setDrawable(_drawable));
            const auto cache = _handle.context();
            if (!cache)
            {
                throw std::runtime_error("The previous drawable context expired during save recovery");
            }
            check(cache->restoreOriginalDefinitions(_handle, _lease).diagnostic);
        }
        // The builder can only deserialize while detached, and it must be
        // reattached together with its retained owner.
        _target.setComponentsOrdered(_otherComponents);
        _builder.deserialize(_definition, {});
        _target.setComponentsOrdered(_components);
        if (_owner)
        {
            _owner->swapResourcePath(_path);
            if (const auto cache = _handle.context())
            {
                check(cache->setExportPath(_handle, _exportPath).diagnostic);
            }
        }
        for (const auto& saved : _instances)
        {
            auto& instance = *saved.component;
            instance.prepareResources(engine);
            if (!instance.resourcesLoaded() || instance.submeshesCount() != saved.slots.size())
            {
                throw std::runtime_error("The previous instance geometry could not be restored");
            }
            for (uint32_t slot = 0; slot < saved.slots.size(); ++slot)
            {
                const auto& value = saved.slots[slot];
                instance.setMaterial(value.material, slot);
                instance.setSubmeshTransform(value.transform, slot);
                instance.setSubmeshName(value.name, slot);
                instance.setSubmeshGroupName(value.groupName, slot);
                instance.setSubmeshVisibility(value.visible, slot);
            }
            instance.prepareResources(engine);
            if (!instance.resourcesLoaded())
            {
                throw std::runtime_error("The previous instance materials could not be restored");
            }
            if (!saved.path.empty())
            {
                instance.recordExportPublication(saved.path, saved.exportBasis);
            }
        }
        if (const auto cache = added.context())
        {
            check(cache->unload(added).diagnostic);
        }
    }

  private:
    scene::Node& _target;
    scene::GeometryBuilderComponent& _builder;
    std::vector<std::shared_ptr<scene::Component>> _components, _otherComponents;
    std::shared_ptr<json::JsonNode> _definition;
    scene::DrawableComponent* _owner = nullptr;
    std::shared_ptr<draw::Drawable> _drawable;
    std::filesystem::path _path, _exportPath;
    draw::DrawableResourceHandle _handle;
    draw::DrawableUsageLease _lease;
    std::vector<InstanceAppearance> _instances;
};

}

bool sameGeometry(const bg2e::geobuild::Recipe& a, const bg2e::geobuild::Recipe& b)
{
    return std::ranges::equal(a.operands(), b.operands(), [](const auto& lhs, const auto& rhs)
    {
        return lhs.id == rhs.id && lhs.operation == rhs.operation && lhs.primitive.kind == rhs.primitive.kind &&
            lhs.primitive.localTransform == rhs.primitive.localTransform &&
            lhs.primitive.tessellation.radialSegments == rhs.primitive.tessellation.radialSegments &&
            lhs.primitive.tessellation.latitudeSegments == rhs.primitive.tessellation.latitudeSegments;
    });
}

bool publishDraft(bg2e::scene::Node& root, const std::shared_ptr<bg2e::scene::Node>& target,
    bool newNode, const Draft& draft, bg2e::draw::Engine& engine, const std::function<bool()>& save,
    const std::function<void()>& reportRecoveryFailure)
{
    auto* builder = target->getComponent<scene::GeometryBuilderComponent>();
    if (!builder || !engine.device())
    {
        throw std::runtime_error("Volume publication requires a builder and initialized draw device");
    }
    const auto result = evaluate(draft.recipe);
    if (const auto* failure = std::get_if<EvaluationError>(&result))
    {
        throw std::runtime_error("Operand " + std::to_string(failure->operandId) + ": " + failure->message);
    }
    const auto regions = extractLogicalRegions(std::get<std::shared_ptr<const EvaluatedGeometry>>(result));
    const auto groups = SurfaceGroups::restore(regions, draft.recipe, draft.groups);
    const auto* owner = builder->outputOwner();
    const auto drawable = owner ? owner->drawable() : nullptr;
    const auto world = newNode ? root.worldMatrix() * target->worldMatrix() : target->worldMatrix();
    auto surface = drawable && sameGeometry(draft.recipe, builder->recipe()) ?
        reuseBakedSurface(regions, SurfaceGroups::restore(regions, builder->recipe(), builder->surfaceGroups()), *drawable->mesh()) :
        bakeSurfaceVertices(regions, world);

    gpu::Device::ResourceUpdateScope boundary(*engine.device());
    PublicationSnapshot snapshot(*target, *builder, static_cast<bool>(save));
    bool attached = false;
    bool published = false;
    const auto rollback = [&]
    {
        try
        {
            if (published && save)
            {
                snapshot.restore(engine);
            }
            if (attached)
            {
                root.removeChild(target);
            }
        }
        catch (...)
        {
            reportRecoveryFailure();
            throw;
        }
    };
    bool saved = false;
    try
    {
        if (newNode)
        {
            root.addChild(target);
            attached = true;
        }
        check(builder->publish(draft.recipe, surface, groups, engine));
        published = true;
        saved = !save || save();
    }
    catch (...)
    {
        rollback();
        throw;
    }
    if (!saved)
    {
        rollback();
    }
    return saved;
}

}
