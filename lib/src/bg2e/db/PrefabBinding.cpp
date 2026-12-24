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

#include "PrefabImport.hpp"
#include "../draw/DrawableCaptureState.hpp"

#include <bg2e/base/Log.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/scene/DrawableRenderComponent.hpp>

#include <algorithm>
#include <exception>
#include <limits>
#include <set>
#include <utility>

namespace bg2e::db::detail {
namespace {

using Owner = scene::DrawableComponent;
using Instance = scene::DrawableInstanceComponent;

void applyAppearance(draw::Drawable& drawable, const PrefabAppearance& appearance)
{
    drawable.setName(appearance.name);
    drawable.setTransform(appearance.transform);
    drawable.setRayTracingEnabled(appearance.tracing);
    for (uint32_t i = 0; i < appearance.parts.size(); ++i)
    {
        const auto& part = appearance.parts[i];
        drawable.setMaterial(part.material, i);
        drawable.setSubmeshTransform(part.transform, i);
        drawable.setSubmeshName(part.name, i);
        drawable.setSubmeshGroupName(part.groupName, i);
        drawable.setSubmeshVisibility(part.visible, i);
    }
}

// Destroy provisional users before unloading exactly the identities this
// insertion created. Other zero-use entries can belong to the editor.
struct RegistrationBatch {
    PrefabRoot& root;
    draw::DrawableCache& cache;
    std::shared_ptr<draw::DrawableCache> previous;
    std::map<std::string, draw::DrawableResourceHandle> handles;
    bool committed = false;

    ~RegistrationBatch()
    {
        root.bindingInProgress = false;
        if (committed)
        {
            return;
        }
        root.setDrawableCacheContext(std::move(previous));
        for (const auto& [id, handle] : handles)
        {
            if (handle.valid())
            {
                const auto removed = cache.unload(handle);
                if (!removed)
                {
                    bg2e_log_warning << "Cannot discard prefab drawable " << id << ": "
                        << removed.diagnostic.message << bg2e_log_end;
                }
            }
        }
    }
};

struct Binding {
    std::string drawableId;
    std::shared_ptr<scene::Component> target;
    std::unique_ptr<Owner> owner;
    std::unique_ptr<Instance> instance;
};

void collectOther(scene::Node& node, std::vector<std::shared_ptr<scene::Component>>& components)
{
    for (const auto& component : node.orderedComponents())
    {
        if (component->typeName() != "Drawable" && component->typeName() != "DrawableInstance")
        {
            components.push_back(component);
        }
    }
    for (const auto& child : node.children())
    {
        collectOther(*child, components);
    }
}

}

std::string loadPrefabComponent(scene::Component& component, draw::Engine& engine, scene::SceneLoadProgress* progress)
{
    return tryPrefabComponent([&]() -> std::string
    {
        component.loadResources(engine, progress);
        if (const auto* render = dynamic_cast<scene::DrawableRenderComponent*>(&component);
            render && !render->resourcesLoaded())
        {
            return "Resources unavailable";
        }
        return {};
    });
}

ProvisionalResources::~ProvisionalResources()
{
    for (const auto& [id, handle] : unadopted)
    {
        if (auto context = handle.context(); context && handle.valid() && context->queryUsage(handle).unused())
        {
            const auto result = context->unload(handle);
            if (!result)
            {
                bg2e_log_warning << "Cannot discard " << id << ": " << result.diagnostic.message << bg2e_log_end;
            }
        }
    }
}

bool PrefabRoot::realize(draw::Engine& engine, std::shared_ptr<draw::DrawableCache> cache,
    std::string& error, scene::SceneLoadProgress* progress, const std::function<bool()>& cancelled)
{
    auto steps = bind(engine, std::move(cache), error, progress, cancelled);
    return steps.finish();
}

PrefabSteps PrefabRoot::bind(draw::Engine& engine, std::shared_ptr<draw::DrawableCache> cache,
    std::string& error, scene::SceneLoadProgress* progress, std::function<bool()> cancelled, bool provisional,
    std::vector<std::string>* warnings)
try
{
    error.clear();
    if (!pending || bindingInProgress || parent() || scene())
    {
        error = "Realize a detached, pending prefab before insertion";
        co_return false;
    }
    if (!cache)
    {
        cache = engine.createDrawableCache();
    }
    if (!cache || !cache->active() || &cache->engine() != &engine)
    {
        error = "Prefab cache is inactive or belongs to another engine";
        co_return false;
    }
    engine.device()->waitIdleForResourceUpdate();
    RegistrationBatch batch{*this, *cache, drawableCacheContext(), {}};
    bindingInProgress = true;
    setDrawableCacheContext(cache);
    std::vector<draw::DrawableUsageLease> jobs;
    std::vector<std::shared_ptr<scene::Component>> skipped;
    std::vector<Binding> bindings;
    bindings.reserve(placements.size());
    for (const auto& placement : placements)
    {
        auto component = placement.component.lock();
        if (!component || !component->ownerNode() || component->ownerNode()->sceneRoot() != this ||
            !resources.contains(placement.drawableId))
        {
            prefabWarning(warnings, "Skipped missing prefab placement for " + placement.drawableId);
            if (component && component->ownerNode() && component->ownerNode()->sceneRoot() == this)
            {
                skipped.push_back(component);
            }
            continue;
        }
        batch.handles.try_emplace(placement.drawableId);
        bindings.push_back({placement.drawableId, std::move(component), {}, {}});
    }
    std::vector<std::shared_ptr<scene::Component>> others;
    collectOther(*this, others);
    if (progress)
    {
        const auto remaining = batch.handles.size() + bindings.size() + others.size() + 1;
        if (progress->loaded < 0 || remaining > size_t(std::numeric_limits<int>::max() - progress->loaded))
        {
            error = "Prefab progress count overflow";
            co_return false;
        }
        progress->total = std::max(progress->total, progress->loaded + static_cast<int>(remaining));
    }
    const auto checkpoint = [&](const std::string& label)
    {
        if (progress)
        {
            if (progress->callback)
            {
                progress->callback(label, progress->loaded, progress->total);
            }
            ++progress->loaded;
        }
        if (cancelled && cancelled())
        {
            error = "Prefab loading cancelled";
            return false;
        }
        return true;
    };
    std::set<std::string> unavailable;
    std::set<std::string> used;
    jobs.reserve(batch.handles.size());
    for (auto& [id, handle] : batch.handles)
    {
        if (!checkpoint("Upload prefab drawable " + id))
        {
            co_return false;
        }
        co_yield 0;
        gpu::Device::ResourceUpdateScope boundary(*engine.device());
        const auto failure = tryPrefabComponent([&]() -> std::string
        {
            const auto& source = resources.at(id);
            auto drawable = std::make_shared<draw::Drawable>();
            drawable->setMesh(source.mesh);
            applyAppearance(*drawable, source.original);
            auto label = source.original.name;
            if (label.find_first_not_of(" \t\r\n") == std::string::npos || label.find('\0') != std::string::npos)
            {
                label = "prefab-drawable-" + std::to_string(jobs.size() + 1) + "-" + identifier();
            }
            auto registered = draw::detail::DrawableCaptureState::registerEmbedded(*cache, std::move(drawable), label,
                [&](draw::Drawable& resource)
                {
                    if (source.owner)
                    {
                        applyAppearance(resource, *source.owner);
                    }
                });
            if (!registered)
            {
                return "Registration failed: " + registered.diagnostic.message;
            }
            handle = std::move(registered.handle);
            auto job = cache->retain(handle, draw::DrawableUse::Job, "prefab-binding:" + handle.identifier());
            if (!job)
            {
                return "Cannot retain drawable: " + job.diagnostic.message;
            }
            jobs.push_back(std::move(job.lease));
            return {};
        });
        if (!failure.empty())
        {
            unavailable.insert(id);
            prefabWarning(warnings, "Skipped drawable " + id + ": " + failure);
        }
    }

    // Prepare independent uses without consuming pending overrides on the
    // detached CPU tree. A failed operation can retry the same root.
    for (auto& binding : bindings)
    {
        const auto& id = binding.drawableId;
        if (!checkpoint("Bind prefab placement " + id))
        {
            co_return false;
        }
        co_yield 0;
        gpu::Device::ResourceUpdateScope boundary(*engine.device());
        const auto& handle = batch.handles.at(id);
        if (unavailable.contains(id))
        {
            skipped.push_back(std::move(binding.target));
            continue;
        }
        const auto failure = tryPrefabComponent([&]() -> std::string
        {
            if (auto* owner = dynamic_cast<Owner*>(binding.target.get()))
            {
                if (owner->drawable() || !resources.at(id).owner)
                {
                    return "unexpected owner binding";
                }
                binding.owner = std::make_unique<Owner>();
                binding.owner->setPriority(owner->priority());
                binding.owner->setIgnoreSerialization(owner->ignoreSerialization());
                const auto result = binding.owner->rebindResource(*cache, handle);
                if (!result.ok())
                {
                    return "Cannot bind drawable: " + result.message;
                }
            }
            else
            {
                auto* instance = dynamic_cast<Instance*>(binding.target.get());
                if (!instance || instance->_handle.valid() || !instance->_pendingAppearance)
                {
                    return "unexpected instance binding";
                }
                binding.instance = std::make_unique<Instance>();
                binding.instance->_debugIdentity = instance->_debugIdentity;
                binding.instance->_pendingAppearance = instance->_pendingAppearance;
                binding.instance->_appearanceBase = instance->_appearanceBase;
                const auto result = binding.instance->bindResource(*cache, handle, true);
                if (!result.ok() || !binding.instance->resourcesLoaded())
                {
                    return "instance material preparation failed " + result.message;
                }
            }
            return {};
        });
        if (!failure.empty())
        {
            prefabWarning(warnings, "Skipped placement " + id + ": " + failure);
            skipped.push_back(std::move(binding.target));
            binding = {};
            continue;
        }
    }
    if (!checkpoint("Load prefab component resources"))
    {
        co_return false;
    }
    {
        // Text needs a scene-wide registry before any paragraph is realized.
        co_yield 0;
        scene::Scene temporary;
        temporary.setSceneRoot(shared_from_this());
        {
            gpu::Device::ResourceUpdateScope boundary(*engine.device());
            temporary.prepareTextFonts();
        }
        for (const auto& component : others)
        {
            if (!checkpoint("Load " + component->typeName()))
            {
                co_return false;
            }
            co_yield 0;
            gpu::Device::ResourceUpdateScope boundary(*engine.device());
            const auto failure = loadPrefabComponent(*component, engine, nullptr);
            if (!failure.empty())
            {
                auto* node = component->ownerNode();
                prefabWarning(warnings, "Skipped " + component->typeName() + " on " +
                    (node ? node->name() : identifier()) + ": " + failure);
                skipped.push_back(component);
            }
        }
        temporary.releaseSceneRoot();
    }
    if (cancelled && cancelled())
    {
        error = "Prefab loading cancelled";
        co_return false;
    }

    if (parent() || scene() || !cache->active() || drawableCacheContext() != cache)
    {
        error = "Prefab destination changed before binding";
        co_return false;
    }
    for (const auto& component : skipped)
    {
        if (component->ownerNode() && component->ownerNode()->sceneRoot() == this)
        {
            discardPrefabComponent(component, warnings);
        }
    }
    std::erase_if(bindings, [&](const Binding& binding)
    {
        if (!binding.target)
        {
            return true;
        }
        auto* node = binding.target->ownerNode();
        if (!node || node->sceneRoot() != this)
        {
            prefabWarning(warnings, "Skipped detached placement " + binding.drawableId);
            return true;
        }
        if ((binding.owner && !binding.owner->resourceHandle().valid()) ||
            (binding.instance && !binding.instance->resourcesLoaded()))
        {
            prefabWarning(warnings, "Skipped unavailable placement " + binding.drawableId);
            discardPrefabComponent(binding.target, warnings);
            return true;
        }
        used.insert(binding.drawableId);
        return false;
    });
    // A failed placement must not keep an otherwise unused cache entry alive.
    // Successful temporary bindings already hold their own leases.
    if (used.size() != batch.handles.size())
    {
        jobs.clear();
        std::erase_if(batch.handles, [&](const auto& entry)
        {
            const auto& [id, handle] = entry;
            if (used.contains(id))
            {
                return false;
            }
            if (handle.valid())
            {
                const auto removed = cache->unload(handle);
                if (!removed)
                {
                    prefabWarning(warnings, "Cannot discard " + id + ": " + removed.diagnostic.message);
                }
            }
            return true;
        });
    }

    // No callbacks, filesystem work or GPU allocations during adoption.
    for (auto& binding : bindings)
    {
        if (binding.owner)
        {
            static_cast<Owner&>(*binding.target).adoptPreparedCopy(*binding.owner);
        }
        else
        {
            auto& target = static_cast<Instance&>(*binding.target);
            auto& prepared = *binding.instance;
            target.adoptBuilderReplacement(prepared);
            target._handle = std::move(prepared._handle);
            target._cache = prepared._cache;
            target._tracing = prepared._tracing;
            target._pendingAppearance.reset();
            target._bindingFailure.clear();
        }
    }
    if (provisional)
    {
        unadopted.swap(batch.handles);
    }
    batch.committed = true;
    pending = false;
    resources.clear();
    placements.clear();
    co_return true;
}
catch (const std::exception& e)
{
    error = e.what();
    co_return false;
}
catch (...)
{
    error = "Cannot realize prefab resources";
    co_return false;
}

}
