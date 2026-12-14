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

#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
#include "SceneRetention.hpp"
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/TriggerComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include "../StageScene.hpp"

#include <bg2e/scene/PolarTransformController.hpp>
#include <bg2e/scene/FixedScaleTransformController.hpp>
#include <bg2e/scene/ChainJoint.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/scene/TextFontComponent.hpp>
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <bg2e/manipulation/SelectableComponent.hpp>
#include <limits>
#include <bg2e/plugin/PluginManager.hpp>
#include <set>
#include <array>
#include <stdexcept>
#include <typeinfo>

namespace bg2e_composer::command {
namespace {
size_t add(size_t a, size_t b)
{
    if (b > std::numeric_limits<size_t>::max() - a)
    {
        throw std::length_error("Retained scene memory overflow");
    }
    return a + b;
}

size_t multiply(size_t a, size_t b)
{
    if (a && b > std::numeric_limits<size_t>::max() / a)
    {
        throw std::length_error("Retained scene memory overflow");
    }
    return a * b;
}

size_t drawableBytes(const std::shared_ptr<const bg2e::draw::Drawable>& drawable)
{
    if (!drawable)
    {
        return 0;
    }
    size_t bytes = sizeof(*drawable);
    if (const auto& mesh = drawable->mesh())
    {
        bytes = add(bytes, multiply(mesh->vertices.capacity(), sizeof(bg2e::geo::VertexPNUUT)));
        bytes = add(bytes, multiply(mesh->indices.capacity(), sizeof(uint32_t)));
        bytes = add(bytes, multiply(mesh->submeshes.capacity(), sizeof(bg2e::geo::Submesh)));
        // Realization keeps a CPU geometry copy as well as native buffers.
        bytes = multiply(bytes, 3);
    }
    std::set<const bg2e::gpu::RayTracingMesh*> acceleration;
    for (const auto& blas : drawable->rayTracingMeshes())
    {
        if (!blas || !blas->isBuilt() || !drawable->drawMesh() ||
            blas->description().vertexBuffer != drawable->drawMesh()->vertexBuffer() ||
            blas->description().indexBuffer != drawable->drawMesh()->indexBuffer())
        {
            throw std::invalid_argument("Retained acceleration geometry must match its raster buffers");
        }
        if (acceleration.insert(blas.get()).second)
        {
            bytes = add(bytes, add(sizeof(*blas), blas->retainedBytes()));
        }
    }
    std::set<const bg2e::gpu::Image*> images;
    std::set<const void*> sources;
    using Attributes = bg2e::base::MaterialAttributes;
    using Getter = std::shared_ptr<bg2e::base::Texture> (Attributes::*)() const;
    const std::array<Getter, 6> getters{&Attributes::albedoTexture, &Attributes::metalnessTexture,
        &Attributes::roughnessTexture, &Attributes::normalTexture, &Attributes::aoTexture, &Attributes::lightEmissionTexture};
    for (uint32_t sub = 0; sub < drawable->submeshesCount(); ++sub)
    {
        bytes = add(bytes, 65536 + drawable->submeshName(sub).capacity() + drawable->submeshGroupName(sub).capacity());
        for (auto getter : getters)
        {
            const auto settings = (drawable->materialDefinition(sub).*getter)();
            if (settings && settings->sourceOwner() && sources.insert(settings->sourceOwner().get()).second)
            {
                bytes = add(bytes, settings->sourceBytes());
            }
        }
        if (!drawable->isLoaded())
        {
            continue;
        }
        for (unsigned slot = 0; slot < 6; ++slot)
        {
            auto texture = drawable->drawMaterial(sub)->texture(static_cast<bg2e::draw::TextureSlot>(slot));
            if (texture && texture->base()->sourceOwner() && sources.insert(texture->base()->sourceOwner().get()).second)
            {
                bytes = add(bytes, texture->base()->sourceBytes());
            }
            auto* image = texture ? texture->image() : nullptr;
            if (image && images.insert(image).second)
            {
                const auto texelBytes = bg2e::gpu::pixelFormatBytes(image->pixelFormat());
                if (!texelBytes)
                {
                    throw std::invalid_argument("The retained image format has no payload size contract");
                }
                size_t storage = 0;
                uint32_t width = image->width(), height = image->height();
                for (uint32_t level = 0; level < image->mipLevels(); ++level)
                {
                    storage = add(storage, multiply(multiply(width, height), texelBytes));
                    width = std::max(1u, width / 2);
                    height = std::max(1u, height / 2);
                }
                storage = multiply(storage, image->arrayLayers());
                if (texture->base()->type() == bg2e::base::Texture::TypeProcedural ||
                    texture->base()->imageFilePath().empty())
                {
                    // Owning pixel snapshots can keep decoded RGBA32F data in
                    // addition to the native image; filesystem sources do not.
                    storage = add(storage, multiply(multiply(image->width(), image->height()), 32));
                }
                bytes = add(bytes, add(storage, 65536));
            }
        }
    }
    return bytes;
}

size_t instanceBytes(const bg2e::scene::DrawableInstanceComponent& component)
{
    size_t bytes = sizeof(component);
    std::set<const bg2e::gpu::Image*> images;
    std::set<const void*> sources;
    using Attributes = bg2e::base::MaterialAttributes;
    using Getter = std::shared_ptr<bg2e::base::Texture> (Attributes::*)() const;
    const std::array<Getter, 6> getters{&Attributes::albedoTexture, &Attributes::metalnessTexture,
        &Attributes::roughnessTexture, &Attributes::normalTexture, &Attributes::aoTexture, &Attributes::lightEmissionTexture};
    for (uint32_t sub = 0; sub < std::max(component.submeshesCount(), component.retainedMaterialCount()); ++sub)
    {
        bytes = add(bytes, 65536);
        if (sub < component.submeshesCount())
        {
            bytes = add(bytes, component.submeshName(sub).capacity() + component.submeshGroupName(sub).capacity());
            for (auto getter : getters)
            {
                const auto settings = (component.effectiveMaterial(sub).*getter)();
                if (settings && settings->sourceOwner() && sources.insert(settings->sourceOwner().get()).second)
                {
                    bytes = add(bytes, settings->sourceBytes());
                }
            }
        }
        if (sub >= component.retainedMaterialCount())
        {
            continue;
        }
        for (unsigned slot = 0; slot < 6; ++slot)
        {
            auto texture = component.drawMaterial(sub)->texture(static_cast<bg2e::draw::TextureSlot>(slot));
            if (texture && texture->base()->sourceOwner() && sources.insert(texture->base()->sourceOwner().get()).second)
            {
                bytes = add(bytes, texture->base()->sourceBytes());
            }
            auto* image = texture ? texture->image() : nullptr;
            if (image && images.insert(image).second)
            {
                const auto texelBytes = bg2e::gpu::pixelFormatBytes(image->pixelFormat());
                if (!texelBytes)
                {
                    throw std::invalid_argument("The retained image format has no payload size contract");
                }
                size_t storage = 0;
                uint32_t width = image->width(), height = image->height();
                for (uint32_t level = 0; level < image->mipLevels(); ++level)
                {
                    storage = add(storage, multiply(multiply(width, height), texelBytes));
                    width = std::max(1u, width / 2);
                    height = std::max(1u, height / 2);
                }
                storage = multiply(storage, image->arrayLayers());
                if (texture->base()->type() == bg2e::base::Texture::TypeProcedural ||
                    texture->base()->imageFilePath().empty())
                {
                    // Owning pixel snapshots can keep decoded RGBA32F data in
                    // addition to the native image; filesystem sources do not.
                    storage = add(storage, multiply(multiply(image->width(), image->height()), 32));
                }
                bytes = add(bytes, add(storage, 65536));
            }
        }
    }
    return bytes;
}

size_t componentBytes(const std::shared_ptr<bg2e::scene::Component>& component, bool preparedEnvironment = false)
{
    if (!supportedComponent(*component))
    {
        throw std::invalid_argument("This component requires an explicit lifetime/memory/undo adapter");
    }
    if (auto environment = std::dynamic_pointer_cast<bg2e::scene::EnvironmentComponent>(component);
        environment && !environment->environmentImage().empty() && !preparedEnvironment)
    {
        throw std::invalid_argument("Environment images require the retained environment resource adapter");
    }
    if (auto camera = std::dynamic_pointer_cast<bg2e::scene::CameraComponent>(component))
    {
        const auto* projection = camera->projection();
        if (projection && typeid(*projection) != typeid(bg2e::math::PerspectiveProjection) &&
            typeid(*projection) != typeid(bg2e::math::OpticalProjection) &&
            typeid(*projection) != typeid(bg2e::math::OrthographicProjection))
        {
            throw std::invalid_argument("Custom projections require a lifetime/restoration adapter");
        }
    }
    size_t bytes = 65536; // Built-in component, authored strings, metadata and tool buffers.
    if (auto collider = std::dynamic_pointer_cast<bg2e::scene::ColliderComponent>(component);
        collider && collider->bakedSurface())
    {
        const auto& mesh = *collider->bakedSurface();
        bytes = add(bytes, multiply(mesh.vertices.capacity(), sizeof(glm::vec3)));
        bytes = add(bytes, multiply(mesh.triangles.capacity(), sizeof(glm::uvec3)));
    }
    if (auto text = std::dynamic_pointer_cast<bg2e::scene::TextComponent>(component))
    {
        bytes = add(bytes, text->retainedCpuBytes());
    }
    if (auto fonts = std::dynamic_pointer_cast<bg2e::scene::TextFontComponent>(component))
    {
        for (const auto& font : fonts->declarations())
        {
            bytes = add(bytes, font.identifier.capacity() + font.path.native().capacity() * sizeof(std::filesystem::path::value_type));
            for (const auto& notice : font.notices)
            {
                bytes = add(bytes, notice.native().capacity() * sizeof(std::filesystem::path::value_type));
            }
        }
    }
    if (auto environment = std::dynamic_pointer_cast<bg2e::scene::EnvironmentComponent>(component))
    {
        bytes = add(bytes, environment->environmentImage().capacity());
    }
    if (auto instance = std::dynamic_pointer_cast<bg2e::scene::DrawableInstanceComponent>(component))
    {
        bytes = add(bytes, instanceBytes(*instance));
    }
    else if (auto drawable = std::dynamic_pointer_cast<bg2e::scene::DrawableRenderComponent>(component))
    {
        bytes = add(bytes, drawableBytes(drawable->drawable()));
    }
    if (auto gizmo = std::dynamic_pointer_cast<bg2e::manipulation::GizmoComponent>(component))
    {
        for (const auto& cached : gizmo->retainedDrawables())
        {
            bytes = add(bytes, drawableBytes(cached));
        }
    }
    return bytes;
}

size_t preservedJsonBytes(const bg2e::json::JsonNode& node)
{
    size_t bytes = sizeof(node);
    if (node.isObject())
    {
        for (const auto& entry : node.objectValue())
        {
            bytes = add(bytes, sizeof(entry) + 4 * sizeof(void*));
            bytes = add(bytes, entry.first.capacity());
            if (entry.second)
            {
                bytes = add(bytes, preservedJsonBytes(*entry.second));
            }
        }
    }
    else if (node.isList())
    {
        bytes = add(bytes, multiply(node.listValue().capacity(), sizeof(bg2e::json::JsonList::value_type)));
        for (const auto& child : node.listValue())
        {
            if (child)
            {
                bytes = add(bytes, preservedJsonBytes(*child));
            }
        }
    }
    else if (node.isString())
    {
        bytes = add(bytes, node.stringValue().capacity());
    }
    return bytes;
}

size_t builderBytes(bg2e::scene::GeometryBuilderComponent& builder)
{
    using namespace bg2e::geobuild;
    const auto& operands = builder.recipe().operands();
    size_t bytes = add(sizeof(builder), multiply(operands.capacity(), sizeof(Operand)));
    for (const auto& operand : operands)
    {
        bytes = add(bytes, operand.primitive.label.capacity());
    }
    const auto& saved = builder.surfaceGroups();
    bytes = add(bytes, multiply(saved.groups.capacity(), sizeof(SurfaceGroup)));
    for (const auto& group : saved.groups)
    {
        bytes = add(bytes, group.label.capacity());
    }
    bytes = add(bytes, multiply(saved.assignments.capacity(), sizeof(SavedGroupAssignment)));
    for (const auto& assignment : saved.assignments)
    {
        bytes = add(bytes, multiply(assignment.region.boundary.capacity(), sizeof(SignatureEdge)));
        bytes = add(bytes, multiply(assignment.region.triangles.capacity(), sizeof(SignatureTriangle)));
    }
    if (!builder.recipeDiagnostic().empty())
    {
        // An unreadable recipe retains its original JSON for lossless saving.
        bytes = add(bytes, builder.recipeDiagnostic().capacity());
        bytes = add(bytes, preservedJsonBytes(*builder.serialize({})));
    }
    return bytes;
}

size_t nodeBytes(const std::shared_ptr<bg2e::scene::Node>& node, bool preparedEnvironment = false)
{
    const auto* instance = node.get();
    if (typeid(*instance) != typeid(bg2e::scene::Node))
    {
        throw std::invalid_argument("Custom nodes require a retained lifetime adapter");
    }
    size_t bytes = add(sizeof(*node), node->name().capacity() + node->identifier().capacity());
    for (const auto& component : node->orderedComponents())
    {
        // Retain the builder with its node. The output components retain their own baked resources.
        if (auto* builder = dynamic_cast<bg2e::scene::GeometryBuilderComponent*>(component.get()))
        {
            bytes = add(bytes, builderBytes(*builder));
        }
        else
        {
            bytes = add(bytes, componentBytes(component, preparedEnvironment));
        }
    }
    for (const auto& child : node->children())
    {
        bytes = add(bytes, nodeBytes(child, preparedEnvironment));
    }
    return bytes;
}
}

bool supportedComponent(const bg2e::scene::Component& component)
{
    using namespace bg2e::scene;
    const auto& type = typeid(component);
    return type == typeid(TransformComponent) || type == typeid(DrawableComponent) || type == typeid(DrawableInstanceComponent) ||
        type == typeid(TextComponent) || type == typeid(TextFontComponent) ||
        type == typeid(TriggerComponent) || type == typeid(ColliderComponent) || type == typeid(RigidBodyComponent) ||
        type == typeid(CharacterControllerComponent) || type == typeid(PlayerControllerComponent) ||
        type == typeid(FirstPersonControllerComponent) ||
        type == typeid(PhysicsDomainComponent) || type == typeid(CameraComponent) || type == typeid(LightComponent) ||
        type == typeid(EnvironmentCaptureComponent) || type == typeid(EnvironmentComponent) || type == typeid(OrbitCameraComponent) ||
        type == typeid(PolarTransformControllerComponent) || type == typeid(FixedScaleTransformControllerComponent) ||
        type == typeid(InputChainJointComponent) || type == typeid(OutputChainJointComponent) ||
        type == typeid(bg2e::manipulation::SelectableComponent) || type == typeid(bg2e::manipulation::GizmoComponent);
}

void requireSupportedTree(const std::shared_ptr<bg2e::scene::Node>& node)
{
    (void)nodeBytes(node); // Validate the entire branch before cloning or retaining it.
}

SceneRetention::SceneRetention(std::shared_ptr<bg2e::scene::Node> value, bool preparedEnvironment)
    : _preparedEnvironment(preparedEnvironment), node(std::move(value))
{
    auto& plugins = bg2e::plugin::PluginManager::get();
    if (!plugins.plugins().empty())
    {
        _registryLease = plugins.registryReadLease();
    }
    // Prepared environment adoption separately accounts retained GPU snapshots.
    // nodeBytes still rejects custom components and unsupported native payloads.
    refreshBudget();
}

SceneRetention::SceneRetention(std::shared_ptr<bg2e::scene::Component> value) : component(std::move(value))
{
    auto& plugins = bg2e::plugin::PluginManager::get();
    if (!plugins.plugins().empty())
    {
        _registryLease = plugins.registryReadLease();
    }
    refreshBudget();
}

size_t SceneRetention::currentBytes() const
{
    return node ? nodeBytes(node, _preparedEnvironment) : componentBytes(component);
}

size_t SceneRetention::growthBytes() const
{
    const auto current = currentBytes();
    return current > bytes ? current - bytes : 0;
}

void SceneRetention::refreshBudget()
{
    auto retained = node ? bg2e::scene::retainDrawableResources(*node, bg2e::draw::DrawableUse::History, "command-history") :
        bg2e::scene::retainDrawableResources(*component, bg2e::draw::DrawableUse::History, "command-history");
    if (!retained.diagnostic.ok())
    {
        throw std::runtime_error(retained.diagnostic.message);
    }
    for (size_t i = 0; i < retained.identities.size(); ++i)
    {
        if (std::find(_resourceIdentities.begin(), _resourceIdentities.end(), retained.identities[i]) == _resourceIdentities.end())
        {
            _resourceIdentities.push_back(retained.identities[i]);
            _resourceUses.push_back(std::move(retained.leases[i]));
        }
    }
    bytes = currentBytes();
}

bool SceneRetention::detached() const
{
    return node ? !node->parent() && !node->scene() : component && !component->ownerNode();
}

void SceneRetention::release(StageScene& stage)
{
    if (node && detached())
    {
        stage.cleanupRetainedNode(node);
    }
    if (component && !component->ownerNode())
    {
        if (auto text = std::dynamic_pointer_cast<bg2e::scene::TextComponent>(component))
        {
            text->releaseResources();
        }
        else if (auto instance = std::dynamic_pointer_cast<bg2e::scene::DrawableInstanceComponent>(component))
        {
            const auto released = instance->releaseResources();
            if (!released.ok())
            {
                throw std::runtime_error(released.message);
            }
        }
        else if (auto drawable = std::dynamic_pointer_cast<bg2e::scene::DrawableComponent>(component))
        {
            if (drawable->drawable() && !drawable->resourceHandle().valid())
            {
                drawable->drawable()->cleanup();
            }
        }
    }
}

}
