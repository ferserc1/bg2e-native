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
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <limits>
#include <cmath>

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

using Placement = std::vector<std::shared_ptr<Component>>;

bool movingOwner(Node* node)
{
    for (; node && !node->getComponent<PhysicsDomainComponent>(); node = node->parent())
    {
        if (node->getComponent<RigidBodyComponent>())
        {
            return true;
        }
    }
    return false;
}

bool sameSurface(const physics::TriangleMesh& baked, const geobuild::SurfaceVertices& surface)
{
    if (baked.vertices.size() != surface.vertices.size() || baked.triangles.size() != surface.indices.size() / 3)
    {
        return false;
    }
    for (size_t i = 0; i < baked.vertices.size(); ++i)
    {
        if (baked.vertices[i] != surface.vertices[i].position)
        {
            return false;
        }
    }
    for (size_t i = 0; i < surface.indices.size(); ++i)
    {
        if (baked.triangles[i / 3][i % 3] != surface.indices[i])
        {
            return false;
        }
    }
    return true;
}

std::shared_ptr<const physics::TriangleMesh> bakeCollision(const geobuild::SurfaceVertices& surface)
{
    if (surface.vertices.size() > std::numeric_limits<uint32_t>::max())
    {
        throw std::invalid_argument("Collision surface exceeds the vertex capacity");
    }
    auto mesh = std::make_shared<physics::TriangleMesh>();
    mesh->vertices.reserve(surface.vertices.size());
    mesh->triangles.reserve(surface.indices.size() / 3);
    for (const auto& vertex : surface.vertices)
    {
        mesh->vertices.push_back(vertex.position);
    }
    for (size_t i = 0; i < surface.indices.size(); i += 3)
    {
        glm::uvec3 triangle;
        for (int j = 0; j < 3; ++j)
        {
            if (surface.indices[i + j] >= mesh->vertices.size())
            {
                throw std::invalid_argument("Collision surface index out of range");
            }
            triangle[j] = static_cast<uint32_t>(surface.indices[i + j]);
        }
        const auto& v = mesh->vertices;
        const auto n = glm::cross(v[triangle.y] - v[triangle.x], v[triangle.z] - v[triangle.x]);
        if (!std::isfinite(glm::dot(n, n)) || !(glm::dot(n, n) > 0))
        {
            throw std::invalid_argument("Degenerate collision surface");
        }
        mesh->triangles.push_back(triangle);
    }
    return mesh;
}

Diagnostic installFirstOwner(Node& node, DrawableComponent* placeholder, std::shared_ptr<draw::Drawable> resource,
    draw::Engine& engine, Placement placement)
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
{
    return publish(std::move(recipe), surface, groups, Destination::Drawable, Collision::TriangleMesh, &engine);
}

draw::DrawableCacheDiagnostic GeometryBuilderComponent::publish(geobuild::Recipe recipe,
    const geobuild::SurfaceVertices& surface, const geobuild::SurfaceGroups& groups,
    Destination destination, Collision collision, draw::Engine* graphics)
try
{
    if (!_owner)
    {
        return {Code::InvalidArgument, "Geometry publication requires an attached builder"};
    }

    if ((destination != Destination::Drawable && destination != Destination::Collider && destination != Destination::Both) ||
        (collision != Collision::TriangleMesh && collision != Collision::ConvexHull) ||
        !surface.revision || surface.revision.get() != &groups.revision() || surface.indices.size() % 3 ||
        surface.indices.size() / 3 != surface.revision->triangleRegions.size())
    {
        return {Code::InvalidArgument, "Invalid destination or inconsistent surface revision"};
    }
    const bool visual = destination != Destination::Collider && !surface.indices.empty();
    const bool physical = destination != Destination::Drawable && !surface.indices.empty();
    auto* owner = _ownsDrawable ? _owner->drawable() : nullptr;
    auto* current = _owner->getComponent<ColliderComponent>();
    const auto* generated = colliderOutput();
    if (physical && current && !generated)
    {
        return {Code::InUse, "This node already has a Collider. Remove the existing Collider from the node "
            "before generating one from the volume."};
    }
    if (visual && !owner && _owner->drawableRender())
    {
        return {Code::InUse, "A requested output belongs to another component"};
    }
    if (physical && collision == Collision::TriangleMesh && movingOwner(_owner))
    {
        return {Code::InvalidArgument, "Moving bodies require a convex hull"};
    }

    auto placement = _owner->orderedComponents();
    const auto original = placement;
    if (physical)
    {
        const auto kind = collision == Collision::TriangleMesh ? ColliderComponent::Kind::TriangleMesh :
            ColliderComponent::Kind::ConvexHull;
        const bool reuse = generated && sameSurface(*generated->bakedSurface(), surface);
        if (!reuse || generated->settings().kind != kind)
        {
            auto baked = reuse ? generated->bakedSurface() : bakeCollision(surface);
            // Validate the requested collision representation before any cache
            // operation. Only portable triangles survive the authoring boundary.
            physics::Runtime runtime;
            if (collision == Collision::ConvexHull)
            {
                runtime.createShape(physics::ConvexHull{baked->vertices});
            }
            else
            {
                runtime.createShape(*baked);
            }
            auto candidate = generated ? std::static_pointer_cast<ColliderComponent>(generated->clone()) :
                std::make_shared<ColliderComponent>();
            candidate->_settings.kind = kind;
            candidate->_bakedSurface = std::move(baked);
            if (generated)
            {
                auto slot = std::ranges::find_if(placement, [current](const auto& item)
                {
                    return item.get() == current;
                });
                *slot = candidate;
            }
            else
            {
                placement.push_back(candidate);
            }
        }
    }
    else if (generated)
    {
        std::erase_if(placement, [generated](const auto& item) { return item.get() == generated; });
    }

    auto output = visual ? geobuild::assembleDrawable(surface, groups) : geobuild::DrawableAssembly{};
    auto savedGroups = groups.save(recipe);
    // Once the owner changes, committing the authored definition cannot fail.
    static_assert(std::is_nothrow_move_assignable_v<geobuild::Recipe>);
    static_assert(std::is_nothrow_move_assignable_v<geobuild::SavedSurfaceGroups>);
    const auto commitDefinition = [&]() noexcept
    {
        _destination = destination;
        _collision = collision;
        _ownsDrawable = visual;
        _ownsCollider = physical;
        _recipe = std::move(recipe);
        _groups = std::move(savedGroups);
        _recipeDiagnostic.clear();
        _unusableRepresentation.reset();
    };

    if (!owner && !output.drawable)
    {
        if (placement != original)
        {
            _owner->setComponentsOrdered(placement);
        }
        commitDefinition();
        return {};
    }
    if (!graphics)
    {
        return {Code::InvalidArgument, "Changing the Drawable requires a draw engine"};
    }
    auto& engine = *graphics;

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
    const auto usage = cache ? cache->queryUsage(handle) : draw::DrawableUsage{};
    const auto count = usage.sceneInstances;
    if (!output.drawable && (count != 0 || !instances.empty() || pendingReference || usage.jobs || usage.frames))
    {
        return {Code::InUse, "Cannot remove the Drawable while instances or live jobs reference its geometry"};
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
        const auto assigned = installFirstOwner(*_owner, owner, std::move(output.drawable), engine, std::move(placement));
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
        // The retained owner must keep its identity for instances. Only the
        // generated collider membership changes, with no user attach hooks.
        if (placement != original)
        {
            _owner->setComponentsOrdered(placement);
        }
        const auto assigned = owner->setDrawable(std::move(output.drawable));
        if (!assigned.ok())
        {
            if (placement != original)
            {
                _owner->setComponentsOrdered(original);
            }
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
