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
#include <chrono>

namespace bg2e_composer {
namespace {
// Capture only evaluated rendering inputs. Controllers and procedural component
// updates must not modify the snapshot during rendering.
std::shared_ptr<bg2e::scene::Node> copyEvaluatedNode(
    const std::shared_ptr<bg2e::scene::Node>& source,
    std::unordered_map<bg2e::scene::Node*, std::shared_ptr<bg2e::scene::Node>>& nodes,
    std::string& warnings)
{
    auto copy = std::make_shared<bg2e::scene::Node>(source->name());
    nodes.emplace(source.get(), copy);
    copy->setDisabled(source->disabled());
    if (source->disabled())
    {
        return copy;
    }
    if (source->transform())
    {
        copy->addComponent(std::make_shared<bg2e::scene::TransformComponent>(source->transform()->matrix()));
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
    else if (auto* component = source->drawableRender())
    {
        auto drawable = component->drawable();
        auto* text = dynamic_cast<bg2e::scene::TextComponent*>(component);
        if (drawable && (!text || text->canRender()))
        {
            copy->addComponent(std::make_shared<bg2e::scene::DrawableComponent>(drawable->clone()));
        }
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

EvaluatedSceneSnapshot::EvaluatedSceneSnapshot(Node source) : sourceRoot(std::move(source))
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
        auto copy = copyEvaluatedNode(source, nodes, warnings);
        if (parent)
        {
            parent->addChild(copy);
        }
        if (!source->disabled())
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
