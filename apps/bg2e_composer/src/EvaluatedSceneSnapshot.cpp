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

#include "EvaluatedSceneSnapshot.hpp"

#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <bg2e/scene/LightComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <bg2e/manipulation/SelectableComponent.hpp>
#include <chrono>
#include <stdexcept>
#include <typeinfo>

namespace bg2e_composer {
namespace {
// Both snapshots share evaluated geometry. Only playback copies behavior.
std::shared_ptr<bg2e::scene::Node> copyEvaluatedNode(
    const std::shared_ptr<bg2e::scene::Node>& source,
    std::unordered_map<bg2e::scene::Node*, std::shared_ptr<bg2e::scene::Node>>& nodes,
    std::string& warnings, bool simulation)
{
    auto copy = std::make_shared<bg2e::scene::Node>(source->name());
    nodes.emplace(source.get(), copy);
    copy->setDisabled(source->disabled());
    copy->setSteady(source->steady());
    if (!simulation && source->disabled())
    {
        return copy;
    }
    if (!simulation && source->transform())
    {
        copy->addComponent(std::make_shared<bg2e::scene::TransformComponent>(source->transform()->matrix()));
    }
    if (auto* owner = source->drawable(); simulation && owner && owner->isSceneGeometry() &&
        !owner->resourceHandle().valid() && owner->resourcesLoaded())
    {
        // Bind an existing realization to its scene cache before borrowing it.
        owner->loadResources(*owner->drawEngine());
    }
    if (auto* instance = source->drawableInstance())
    {
        if (auto cloned = instance->clone())
        {
            copy->addComponent(std::move(cloned));
        }
        else
        {
            warnings += " Warning: " + source->name() + ": instance occluder could not be captured.";
        }
    }
    else if (auto* owner = source->drawable(); owner && owner->resourceHandle().valid() && owner->resourcesLoaded())
    {
        const auto cache = owner->resourceHandle().context();
        auto instance = std::make_shared<bg2e::scene::DrawableInstanceComponent>();
        const auto bound = instance->setResource(*cache, owner->resourceHandle());
        if (!bound.ok())
        {
            throw std::runtime_error(bound.message);
        }
        instance->setRayTracingEnabled(owner->rayTracingEnabled());
        for (uint32_t sub = 0; sub < owner->submeshesCount(); ++sub)
        {
            instance->setMaterial(owner->effectiveMaterial(sub), sub);
            const auto transform = owner->submeshTransform(sub);
            instance->setSubmeshTransform(transform, sub);
            if (instance->localSubmeshTransform(sub) != transform)
            {
                throw std::runtime_error("Cannot capture owner submesh placement: " + source->name());
            }
            instance->setSubmeshName(owner->submeshName(sub), sub);
            instance->setSubmeshGroupName(owner->submeshGroupName(sub), sub);
            instance->setSubmeshVisibility(owner->submeshVisibility(sub), sub);
        }
        instance->prepareResources(cache->engine());
        if (!instance->resourcesLoaded())
        {
            throw std::runtime_error("Cannot capture owner appearance: " + source->name());
        }
        copy->addComponent(std::move(instance));
    }
    else if (auto* component = source->drawableRender(); !simulation && component)
    {
        auto drawable = component->drawable();
        auto* text = dynamic_cast<bg2e::scene::TextComponent*>(component);
        if (drawable && (!text || text->canRender()))
        {
            copy->addComponent(std::make_shared<bg2e::scene::DrawableComponent>(drawable->clone()));
        }
    }
    if (simulation)
    {
        for (const auto& component : source->orderedComponents())
        {
            // The renderable above is the evaluated output of any geometry builder.
            if (component.get() == source->drawableInstance() ||
                (component.get() == source->drawable() && copy->drawableInstance()) ||
                dynamic_cast<bg2e::scene::GeometryBuilderComponent*>(component.get()) ||
                dynamic_cast<bg2e::manipulation::GizmoComponent*>(component.get()) ||
                dynamic_cast<bg2e::manipulation::SelectableComponent*>(component.get()))
            {
                continue;
            }
            auto cloned = component->clone();
            const auto* original = component.get();
            const auto* replica = cloned.get();
            if (!replica || replica == original || replica->ownerNode() || typeid(*replica) != typeid(*original))
            {
                throw std::invalid_argument("Cannot isolate component: " + component->typeName());
            }
            cloned->setPriority(component->priority());
            cloned->setIgnoreSerialization(component->ignoreSerialization());
            copy->addComponent(std::move(cloned));
        }
        return copy;
    }
    if (auto* light = source->light())
    {
        copy->addComponent(light->clone());
    }
    if (auto* environment = source->environment())
    {
        copy->addComponent(environment->clone());
    }
    return copy;
}

}

EvaluatedSceneSnapshot::EvaluatedSceneSnapshot(Node source, bool simulation)
    : sourceRoot(std::move(source)), _simulation(simulation)
{
    pending.emplace_back(sourceRoot, nullptr);
}

bool EvaluatedSceneSnapshot::advance()
{
    if (scene)
    {
        return true;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(4);
    while (!pending.empty())
    {
        auto [source, parent] = std::move(pending.back());
        pending.pop_back();
        auto copy = copyEvaluatedNode(source, nodes, warnings, _simulation);
        if (parent)
        {
            parent->addChild(copy);
        }
        if (_simulation || !source->disabled())
        {
            const auto& children = source->children();
            for (auto it = children.rbegin(); it != children.rend(); ++it)
            {
                pending.emplace_back(*it, copy);
            }
        }
        if (std::chrono::steady_clock::now() >= deadline && !pending.empty())
        {
            return false;
        }
    }
    auto root = nodes.at(sourceRoot.get());
    if (!root->transform())
    {
        root->addComponent(std::make_shared<bg2e::scene::TransformComponent>());
    }
    root->transform()->setMatrix(sourceRoot->worldMatrix());
    scene = std::make_shared<bg2e::scene::Scene>();
    scene->setSceneRoot(root);
    auto* source = sourceRoot->scene();
    if (source && source->hasExplicitMainEnvironment())
    {
        auto* environment = source->mainEnvironment();
        auto found = environment ? nodes.find(environment->ownerNode()) : nodes.end();
        scene->setMainEnvironment(found == nodes.end() ? nullptr : found->second->environment());
    }
    return true;
}

}
