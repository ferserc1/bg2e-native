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

#include <bg2e/scene/GeometryBuilderComponent.hpp>

#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/MaterialBase.hpp>
#include <bg2e/draw/ShaderData.hpp>
#include <bg2e/geobuild/DrawableAssembly.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/scene/Node.hpp>

#include <algorithm>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace bg2e::scene {

namespace {

using Code = draw::DrawableCacheCode;
using Diagnostic = draw::DrawableCacheDiagnostic;

void findInstances(Node& node, const draw::DrawableResourceHandle& handle,
    const std::filesystem::path& ownerPath, const draw::DrawableCache* cache,
    std::vector<DrawableInstanceComponent*>& bound, bool& pendingReference)
{
    if (auto* instance = node.drawableInstance())
    {
        if (handle.valid() && instance->resourceHandle() == handle)
        {
            bound.push_back(instance);
        }
        else if (!instance->resourceHandle().valid())
        {
            const auto path = instance->resourcePath();
            pendingReference = pendingReference || (!path.empty() &&
                (path == ownerPath || (cache && cache->find(path).handle == handle)));
        }
    }
    for (const auto& child : node.children())
    {
        findInstances(*child, handle, ownerPath, cache, bound, pendingReference);
    }
}

Diagnostic installFirstOwner(Node& node, DrawableComponent* placeholder, std::shared_ptr<draw::Drawable> resource,
    draw::Engine& engine)
{
    auto cache = node.drawableCacheContext();
    if (!cache || !cache->active())
    {
        cache = engine.drawableCache().shared_from_this();
    }
    if (&cache->engine() != &engine)
    {
        return {Code::CrossDevice, "Geometry builder node belongs to another draw engine"};
    }

    auto candidate = std::make_shared<DrawableComponent>();
    auto placement = node.orderedComponents();
    if (placeholder)
    {
        const auto original = std::ranges::find_if(placement, [placeholder](const auto& component)
        {
            return component.get() == placeholder;
        });
        *original = candidate;
    }
    else
    {
        placement.push_back(candidate);
    }
    const auto assigned = candidate->setDrawable(resource);
    if (!assigned.ok())
    {
        return assigned;
    }

    const auto registered = cache->registerProcedural(resource, resource->name());
    if (!registered)
    {
        return registered.diagnostic;
    }
    try
    {
        const auto bound = candidate->rebindResource(*cache, registered.handle);
        if (bound.ok())
        {
            node.setComponentsOrdered(placement);
            return {};
        }
        placement.clear();
        candidate.reset();
        (void)cache->unload(registered.handle);
        return bound;
    }
    catch (...)
    {
        placement.clear();
        candidate.reset();
        (void)cache->unload(registered.handle);
        throw;
    }
}

}

draw::DrawableCacheDiagnostic GeometryBuilderComponent::publish(geobuild::Recipe recipe,
    const geobuild::SurfaceVertices& surface, const geobuild::SurfaceGroups& groups, draw::Engine& engine)
try
{
    if (!_owner)
    {
        return {Code::InvalidArgument, "Geometry publication requires an attached builder"};
    }

    auto output = geobuild::assembleDrawable(surface, groups);
    auto savedGroups = groups.save(recipe);
    // Once the owner changes, committing the authored definition cannot fail.
    static_assert(std::is_nothrow_move_assignable_v<geobuild::Recipe>);
    static_assert(std::is_nothrow_move_assignable_v<geobuild::SavedSurfaceGroups>);
    const auto commitDefinition = [&]() noexcept
    {
        _recipe = std::move(recipe);
        _groups = std::move(savedGroups);
        _recipeDiagnostic.clear();
        _unusableRepresentation.reset();
    };

    auto* owner = _owner->drawable();
    if (!owner && !output.drawable)
    {
        commitDefinition();
        return {};
    }

    const auto previous = owner ? owner->drawable() : nullptr;
    const auto handle = owner ? owner->resourceHandle() : draw::DrawableResourceHandle{};
    const auto cache = handle.context();
    if ((cache && &cache->engine() != &engine) || (previous && previous->engine() && previous->engine() != &engine))
    {
        return {Code::CrossDevice, "Geometry builder output belongs to another draw engine"};
    }

    std::vector<DrawableInstanceComponent*> instances;
    bool pendingReference = false;
    if (owner)
    {
        findInstances(*_owner->sceneRoot(), handle, owner->resourcePath(), cache.get(), instances, pendingReference);
    }
    const auto count = cache ? cache->queryUsage(handle).sceneInstances : 0;
    if (!output.drawable && (count != 0 || !instances.empty() || pendingReference))
    {
        return {Code::InUse, "Cannot remove the Drawable while instances reference its geometry"};
    }
    if (output.drawable && (pendingReference || count != instances.size()))
    {
        return {Code::InUse, "Resolve all Drawable instances in this scene before replacing their geometry"};
    }
    auto* device = engine.device();
    if (!device)
    {
        return {Code::InvalidArgument, "Geometry publication requires an initialized draw device"};
    }

    gpu::Device::ResourceUpdateScope boundary(*device);
    if (!output.drawable)
    {
        auto placement = _owner->orderedComponents();
        std::erase_if(placement, [owner](const auto& component) { return component.get() == owner; });
        _owner->setComponentsOrdered(placement);
        commitDefinition();
        return {};
    }

    auto& next = *output.drawable;
    auto name = previous ? previous->name() : _owner->name();
    next.setName(name.empty() ? "geometry-builder" : name);
    if (previous)
    {
        if (!cache || !previous->isLoaded())
        {
            return {Code::InvalidArgument, "Realize the existing Drawable owner before replacing its geometry"};
        }
        const auto retained = std::min(previous->submeshesCount(), next.submeshesCount());
        for (std::uint32_t slot = 0; slot < retained; ++slot)
        {
            // Live edits are authoritative. Load clones this definition into the
            // new live material, keeping saved and realized slots in agreement.
            next.setMaterial(previous->material(slot), slot);
        }
        next.setRayTracingEnabled(previous->rayTracingEnabled());
    }
    else if (owner && !owner->resourcePath().empty())
    {
        return {Code::InvalidArgument, "Load the existing baked Drawable before replacing its geometry"};
    }
    next.load(&engine);
    for (const auto& material : next.materials())
    {
        (void)draw::packMaterial(*material);
    }

    if (!previous)
    {
        const auto assigned = installFirstOwner(*_owner, owner, std::move(output.drawable), engine);
        if (!assigned.ok())
        {
            return assigned;
        }
    }
    else
    {
        std::vector<std::shared_ptr<DrawableInstanceComponent>> prepared;
        prepared.reserve(instances.size());
        for (const auto* instance : instances)
        {
            prepared.push_back(instance->cloneForResourceReplacement(next));
        }
        const auto assigned = owner->setDrawable(std::move(output.drawable));
        if (!assigned.ok())
        {
            return assigned;
        }
        // The cache advanced exactly one revision. All appearance definitions,
        // textures and leases were prepared before the resource was exchanged.
        for (std::size_t i = 0; i < instances.size(); ++i)
        {
            instances[i]->adoptBuilderReplacement(*prepared[i]);
        }
    }

    commitDefinition();
    return {};
}
catch (const std::invalid_argument& error)
{
    return {Code::InvalidArgument, error.what()};
}
catch (const std::exception& error)
{
    return {Code::ResourceFailed, error.what()};
}

}
