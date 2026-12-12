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
#include "../../command/Dispatcher.hpp"
#include "../../command/SceneRetention.hpp"

#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/MaterialBase.hpp>
#include <bg2e/geobuild/SurfaceVertices.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/Node.hpp>

#include <algorithm>
#include <limits>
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
    std::weak_ptr<scene::Component> component;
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
        auto& snapshot = snapshots.emplace_back();
        snapshot.component = instance->weak_from_this();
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
    PublicationSnapshot(scene::Node& target, scene::GeometryBuilderComponent& builder, bool retain)
        : _target(target), _builder(builder)
    {
        if (retain)
        {
            _retained = std::make_shared<command::SceneRetention>(target.shared_from_this());
        }
        _components = target.orderedComponents();
        _otherComponents = _components;
        std::erase_if(_otherComponents, [&](const auto& component)
        {
            return component.get() == &builder || component.get() == builder.outputOwner() ||
                component.get() == builder.colliderOutput();
        });
        _definition = builder.serializeReferences({});
        if (auto* owner = target.drawable(); owner && owner == builder.outputOwner())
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

    size_t bytes() const
    {
        size_t total = _retained->bytes + _definition->serialize().size() * 16 + 65536;
        for (const auto& saved : _instances)
        {
            total += saved.slots.size() * 65536 + saved.path.native().size() * sizeof(std::filesystem::path::value_type);
        }
        return total;
    }

    // Save and Save As can resolve new export paths after command admission.
    // Remember them while this version is still installed.
    void capturePaths()
    {
        const auto cache = _handle.context();
        if (!_owner || !cache)
        {
            return;
        }
        const auto info = cache->inspect(_handle);
        if (!info)
        {
            throw std::runtime_error("Volume output is no longer available");
        }
        _path = _owner->resourcePath();
        _exportPath = info->exportPath;
        for (auto& saved : _instances)
        {
            auto instance = std::dynamic_pointer_cast<scene::DrawableInstanceComponent>(saved.component.lock());
            if (!instance || instance->resourceHandle() != _handle)
            {
                throw std::runtime_error("A volume instance changed its geometry source");
            }
            saved.path = instance->resourcePath();
            const auto entry = std::ranges::find(info->publishedExports, saved.path, &draw::DrawableExportPublication::path);
            if (entry != info->publishedExports.end())
            {
                saved.exportBasis = entry->submeshTransforms;
            }
        }
    }

    bool removable() const
    {
        const auto cache = _handle.context();
        if (!cache)
        {
            return true;
        }
        const auto usage = cache->queryUsage(_handle);
        return !usage.sceneInstances && !usage.jobs && !usage.frames;
    }

    const scene::DrawableComponent* owner() const
    {
        return _owner;
    }

    void restore(draw::Engine& engine, bool rollback = false)
    {
        const auto* current = _builder.outputOwner();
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
            auto path = _path;
            _owner->swapResourcePath(path);
            if (const auto cache = _handle.context())
            {
                check(cache->setExportPath(_handle, _exportPath).diagnostic);
            }
        }
        for (const auto& saved : _instances)
        {
            auto component = std::dynamic_pointer_cast<scene::DrawableInstanceComponent>(saved.component.lock());
            if (!component || component->resourceHandle() != _handle)
            {
                throw std::runtime_error("A retained volume instance changed its geometry source");
            }
            auto& instance = *component;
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
        if (const auto cache = added.context(); rollback && cache && cache->queryUsage(added).unused())
        {
            check(cache->unload(added).diagnostic);
        }
    }

  private:
    std::shared_ptr<command::SceneRetention> _retained;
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

// The preview is already staged at the stopped renderer boundary. Adopt it
// once, then replay retained versions without evaluating the recipe again.
class PublishVolume final : public app::Command {
public:
    PublishVolume(scene::Node& root, std::shared_ptr<scene::Node> target, bool inserted, draw::Engine& engine,
        std::shared_ptr<PublicationSnapshot> before, std::shared_ptr<PublicationSnapshot> after)
        : _root(root.weak_from_this()), _target(std::move(target)), _inserted(inserted), _engine(engine),
          _before(std::move(before)), _after(std::move(after)), _beforeBytes(_before->bytes()), _afterBytes(_after->bytes())
    {
    }

    const app::CommandInfo& info() const noexcept override
    {
        return _info;
    }

    app::CommandMemory memory() const override
    {
        return {sizeof(*this), {{_before, _beforeBytes}, {_after, _afterBytes}}};
    }

    app::CommandResult execute() noexcept override
    {
        return {app::CommandStatus::Applied, {}};
    }

    app::CommandResult undo() noexcept override
    {
        return restore(false);
    }

    app::CommandResult redo() noexcept override
    {
        return restore(true);
    }

private:
    app::CommandResult restore(bool forward) noexcept
    {
        using Status = app::CommandStatus;
        auto root = _root.lock();
        const auto& from = forward ? _before : _after;
        const auto& to = forward ? _after : _before;
        if (!root || !_engine.device() || (_inserted && (forward ? _target->parent() != nullptr :
            _target->parent() != root.get())))
        {
            return {Status::Rejected, "Volume target is unavailable"};
        }
        if (from->owner() && from->owner() != to->owner() && !from->removable())
        {
            return {Status::Rejected, "Volume output is still in use"};
        }
        try
        {
            gpu::Device::ResourceUpdateScope boundary(*_engine.device());
            if (_inserted)
            {
                // Keep the entire detached branch alive, including cache identities.
                scene::Node::ChildList list{root, root->children()};
                if (forward)
                {
                    list.children.push_back(_target);
                }
                else
                {
                    std::erase(list.children, _target);
                }
                scene::Node::setChildLists({std::move(list)});
            }
            else
            {
                from->capturePaths();
                try
                {
                    to->restore(_engine);
                }
                catch (...)
                {
                    try
                    {
                        from->restore(_engine);
                    }
                    catch (...)
                    {
                        return {Status::Faulted, "Volume replay recovery failed"};
                    }
                    throw;
                }
            }
            return {Status::Applied, {}};
        }
        catch (...)
        {
            return {Status::Failed, "Could not restore the Volume publication"};
        }
    }

    app::CommandInfo _info{"Apply Volume", "geometry.volume"};
    std::weak_ptr<scene::Node> _root;
    std::shared_ptr<scene::Node> _target;
    bool _inserted;
    draw::Engine& _engine;
    std::shared_ptr<PublicationSnapshot> _before, _after;
    size_t _beforeBytes, _afterBytes;
};

}

bool centerRecipe(Recipe& recipe, const EvaluatedGeometry& geometry)
{
    if (geometry.indices.empty())
    {
        return false;
    }

    auto minimum = geometry.positions.at(geometry.indices.front());
    auto maximum = minimum;
    for (const auto index : geometry.indices)
    {
        const auto& position = geometry.positions.at(index);
        minimum = glm::min(minimum, position);
        maximum = glm::max(maximum, position);
    }
    const auto center = (minimum + maximum) * 0.5;
    // Ignore residual rounding from the float operand matrices on repeated clicks.
    const auto tolerance = (maximum - minimum) * double(std::numeric_limits<float>::epsilon());
    if (glm::all(glm::lessThanEqual(glm::abs(center), tolerance)))
    {
        return false;
    }

    auto operands = recipe.operands();
    for (auto& operand : operands)
    {
        auto& translation = operand.primitive.localTransform[3];
        translation = glm::vec4(glm::dvec3(translation) - center, 1.0f);
    }
    auto centered = Recipe::restore(std::move(operands), recipe.lastIssuedId());
    if (!centered)
    {
        return false;
    }
    recipe = std::move(*centered);
    return true;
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
    const std::function<void()>& reportRecoveryFailure, std::shared_ptr<const LogicalRegions> regions,
    command::Dispatcher* dispatcher)
{
    auto* builder = target->getComponent<scene::GeometryBuilderComponent>();
    if (!builder || !engine.device())
    {
        throw std::runtime_error("Volume publication requires a builder and initialized draw device");
    }
    if (!regions)
    {
        const auto result = evaluate(draft.recipe);
        if (const auto* failure = std::get_if<EvaluationError>(&result))
        {
            throw std::runtime_error("Operand " + std::to_string(failure->operandId) + ": " + failure->message);
        }
        regions = extractLogicalRegions(std::get<std::shared_ptr<const EvaluatedGeometry>>(result));
    }
    const auto groups = SurfaceGroups::restore(regions, draft.recipe, draft.groups);
    const auto* owner = builder->outputOwner();
    const auto drawable = owner ? owner->drawable() : nullptr;
    const auto world = newNode ? root.worldMatrix() * target->worldMatrix() : target->worldMatrix();
    auto surface = drawable && sameGeometry(draft.recipe, builder->recipe()) ?
        reuseBakedSurface(regions, SurfaceGroups::restore(regions, builder->recipe(), builder->surfaceGroups()), *drawable->mesh()) :
        bakeSurfaceVertices(regions, world);

    gpu::Device::ResourceUpdateScope boundary(*engine.device());
    std::shared_ptr<PublicationSnapshot> snapshot;
    if (save || dispatcher)
    {
        snapshot = std::make_shared<PublicationSnapshot>(*target, *builder, dispatcher != nullptr);
    }
    bool attached = false;
    bool published = false;
    const auto rollback = [&]
    {
        try
        {
            if (published && snapshot)
            {
                snapshot->restore(engine, true);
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
        check(builder->publish(draft.recipe, surface, groups, draft.destination, draft.collision, &engine));
        published = true;
        app::CommandAdmission admission;
        if (dispatcher)
        {
            auto after = std::make_shared<PublicationSnapshot>(*target, *builder, true);
            admission = dispatcher->preparePublication(std::make_unique<PublishVolume>(
                root, target, newNode, engine, snapshot, std::move(after)));
            if (!admission.reservation)
            {
                throw std::runtime_error(std::string(admission.result.message));
            }
        }
        saved = !save || save();
        if (saved && dispatcher)
        {
            auto& history = dispatcher->history();
            const auto result = history.execute(std::move(admission.reservation));
            if (!result.accepted())
            {
                throw std::runtime_error(std::string(result.message));
            }
            if (save && !history.markSaved().accepted())
            {
                reportRecoveryFailure();
            }
        }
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
