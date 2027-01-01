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

#include <bg2e/scene/PrimitiveDrawableComponent.hpp>
#include "SceneRetention.hpp"
#include "../StageScene.hpp"

#include <bg2e/scene/ComponentEditing.hpp>
#include <bg2e/db/detail/PrefabOperation.hpp>
#include <bg2e/base/Log.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/scene/UserInterfaceComponent.hpp>
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <bg2e/plugin/PluginManager.hpp>
#include <algorithm>
#include <stdexcept>
#include <typeinfo>

namespace bg2e_composer::command {
namespace {
void validateDrawable(const std::shared_ptr<const bg2e::draw::Drawable>& drawable)
{
    if (!drawable)
    {
        return;
    }
    for (const auto& blas : drawable->rayTracingMeshes())
    {
        if (!blas || !blas->isBuilt() || !drawable->drawMesh() ||
            blas->description().vertexBuffer != drawable->drawMesh()->vertexBuffer() ||
            blas->description().indexBuffer != drawable->drawMesh()->indexBuffer())
        {
            throw std::invalid_argument("Retained acceleration geometry must match its raster buffers");
        }
    }
}

bool needsEnvironmentAdapter(const std::shared_ptr<bg2e::scene::Component>& component)
{
    const auto environment = std::dynamic_pointer_cast<bg2e::scene::EnvironmentComponent>(component);
    return environment && !environment->environmentImage().empty();
}

bool needsProjectionAdapter(const std::shared_ptr<bg2e::scene::Component>& component)
{
    const auto camera = std::dynamic_pointer_cast<bg2e::scene::CameraComponent>(component);
    const auto* projection = camera ? camera->projection() : nullptr;
    return projection && typeid(*projection) != typeid(bg2e::math::PerspectiveProjection) &&
        typeid(*projection) != typeid(bg2e::math::OpticalProjection) &&
        typeid(*projection) != typeid(bg2e::math::OrthographicProjection);
}

void validateComponent(const std::shared_ptr<bg2e::scene::Component>& component, bool preparedEnvironment)
{
    if (!bg2e::scene::editing::supportsComponent(*component))
    {
        throw std::invalid_argument("Unsupported component in retained scene: " + component->typeName());
    }
    if (!preparedEnvironment && needsEnvironmentAdapter(component))
    {
        throw std::invalid_argument("Environment images require the retained environment resource adapter");
    }
    if (needsProjectionAdapter(component))
    {
        throw std::invalid_argument("Custom projections require a lifetime/restoration adapter");
    }
    if (auto drawable = std::dynamic_pointer_cast<bg2e::scene::DrawableComponent>(component))
    {
        validateDrawable(drawable->drawable());
    }
    if (auto gizmo = std::dynamic_pointer_cast<bg2e::manipulation::GizmoComponent>(component))
    {
        for (const auto& cached : gizmo->retainedDrawables())
        {
            validateDrawable(cached);
        }
    }
}

void validateTree(const std::shared_ptr<bg2e::scene::Node>& node, bool preparedEnvironment)
{
    const auto* instance = node.get();
    if (typeid(*instance) != typeid(bg2e::scene::Node) && !bg2e::db::detail::isBoundPrefabRoot(*instance))
    {
        throw std::invalid_argument("Custom nodes require a retained lifetime adapter");
    }
    for (const auto& component : node->orderedComponents())
    {
        // The builder stays with its node. Validate its output components independently.
        if (!dynamic_cast<bg2e::scene::GeometryBuilderComponent*>(component.get()))
        {
            validateComponent(component, preparedEnvironment);
        }
    }
    for (const auto& child : node->children())
    {
        validateTree(child, preparedEnvironment);
    }
}
}

void preparePrefabForHistory(bg2e::scene::Node& node, std::vector<std::string>& warnings)
{
    // Work on a snapshot. Detaching a component changes the ordered list.
    const auto components = node.orderedComponents();
    for (const auto& component : components)
    {
        if (dynamic_cast<bg2e::scene::GeometryBuilderComponent*>(component.get()))
        {
            continue;
        }
        if (bg2e::scene::editing::supportsComponent(*component) &&
            !needsEnvironmentAdapter(component) && !needsProjectionAdapter(component))
        {
            continue;
        }
        warnings.push_back("Skipped " + component->typeName() + " on " + node.name() +
            ": Composer cannot retain this component for undo");
        bg2e_log_warning << warnings.back() << bg2e_log_end;
        node.removeComponent(component);
    }
    for (const auto& child : node.children())
    {
        preparePrefabForHistory(*child, warnings);
    }
}

bool supportedComponent(const bg2e::scene::Component& component)
{
    // Specialized built-in adapters do not apply to plugin subclasses.
    return bg2e::scene::editing::supportsComponent(component) &&
        !bg2e::scene::editing::isEditableComponent(component.typeName());
}

void requireSupportedTree(const std::shared_ptr<bg2e::scene::Node>& node)
{
    bg2e::scene::editing::validateBranch(*node);
    validateTree(node, false);
}

SceneRetention::SceneRetention(std::shared_ptr<bg2e::scene::Node> value, bool preparedEnvironment)
    : _preparedEnvironment(preparedEnvironment), node(std::move(value))
{
    auto& plugins = bg2e::plugin::PluginManager::get();
    if (!plugins.plugins().empty())
    {
        _registryLease = plugins.registryReadLease();
    }
    refreshResources();
}

SceneRetention::SceneRetention(std::shared_ptr<bg2e::scene::Component> value) : component(std::move(value))
{
    auto& plugins = bg2e::plugin::PluginManager::get();
    if (!plugins.plugins().empty())
    {
        _registryLease = plugins.registryReadLease();
    }
    refreshResources();
}

void SceneRetention::refreshResources()
{
    if (node)
    {
        validateTree(node, _preparedEnvironment);
    }
    else
    {
        validateComponent(component, false);
    }
    auto retained = node ? bg2e::scene::retainDrawableResources(*node, bg2e::draw::DrawableUse::History, "command-history") :
        bg2e::scene::retainDrawableResources(*component, bg2e::draw::DrawableUse::History, "command-history");
    if (!retained.diagnostic.ok())
    {
        throw std::runtime_error(retained.diagnostic.message);
    }
    // Reserve both arrays before recording identities so a failed allocation
    // cannot leave an identity without its corresponding usage lease.
    _resourceIdentities.reserve(_resourceIdentities.size() + retained.identities.size());
    _resourceUses.reserve(_resourceUses.size() + retained.leases.size());
    for (size_t i = 0; i < retained.identities.size(); ++i)
    {
        if (std::find(_resourceIdentities.begin(), _resourceIdentities.end(), retained.identities[i]) == _resourceIdentities.end())
        {
            _resourceIdentities.push_back(retained.identities[i]);
            _resourceUses.push_back(std::move(retained.leases[i]));
        }
    }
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
        if (auto primitive = std::dynamic_pointer_cast<bg2e::scene::PrimitiveDrawableComponent>(component))
        {
            primitive->releaseResources();
        }
        else if (auto panel = std::dynamic_pointer_cast<bg2e::scene::UserInterfaceComponent>(component))
        {
            panel->releaseResources();
        }
        else if (auto text = std::dynamic_pointer_cast<bg2e::scene::TextComponent>(component))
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
