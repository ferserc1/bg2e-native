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

#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
#include "AppDelegate.hpp"
#include "command/material/MaterialCommands.hpp"

#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/Renderer.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/draw/Texture.hpp>
#include <bg2e/base/Texture.hpp>
#include <bg2e/db/image.hpp>
#include <bg2e/geo/UvAtlasValidator.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <bg2e/scene/LightComponent.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <cstdio>

#include <atomic>
#include <chrono>
#include <cmath>
#include <exception>
#include <functional>
#include <set>
#include <stdexcept>

namespace bg2e_composer {

namespace {
std::shared_ptr<const bg2e::draw::Drawable> bakeResource(const bg2e::scene::DrawableRenderComponent& component)
{
    if (const auto* instance = dynamic_cast<const bg2e::scene::DrawableInstanceComponent*>(&component))
    {
        const auto cache = instance->resourceHandle().context();
        return cache ? cache->resolve(instance->resourceHandle()) : nullptr;
    }
    return component.drawable();
}


struct GeneratedImageSource {
    std::filesystem::path directory;
    ~GeneratedImageSource()
    {
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
    }
};

// Capture only evaluated rendering inputs. Controllers and procedural component
// updates must not write into the scene used by an in-progress bake.
std::shared_ptr<bg2e::scene::Node> snapshotBakeNode(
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
                throw std::runtime_error("Cannot capture owner submesh placement for bake: " + source->name());
            }
            instance->setSubmeshName(owner->submeshName(sub), sub);
            instance->setSubmeshGroupName(owner->submeshGroupName(sub), sub);
            instance->setSubmeshVisibility(owner->submeshVisibility(sub), sub);
        }
        instance->prepareResources(cache->engine());
        if (!instance->resourcesLoaded())
        {
            throw std::runtime_error("Cannot capture owner appearance for bake: " + source->name());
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
    for (const auto& child : source->children())
    {
        copy->addChild(snapshotBakeNode(child, nodes, warnings));
    }
    return copy;
}
}

void AppDelegate::exportEnvironmentCapture(std::shared_ptr<bg2e::scene::EnvironmentCaptureComponent> component,
    const std::filesystem::path& folder)
{
    const auto generation = document()->generation;
    enqueueRendererUpdate(rendererGeneration(), [this, generation, component, folder](auto&)
    {
        if (!document() || document()->generation != generation || !component->ownerNode() ||
            !_stage->contains(component->ownerNode()) || component->directory() != folder)
        {
            return;
        }
        try
        {
            std::string warnings;
            std::unordered_map<bg2e::scene::Node*, std::shared_ptr<bg2e::scene::Node>> nodes;
            auto root = snapshotBakeNode(document()->root, nodes, warnings);
            if (!warnings.empty())
            {
                throw std::runtime_error(warnings);
            }
            if (!root->transform())
            {
                root->addComponent(std::make_shared<bg2e::scene::TransformComponent>());
            }
            root->transform()->setMatrix(document()->root->worldMatrix());
            auto copy = std::static_pointer_cast<bg2e::scene::EnvironmentCaptureComponent>(component->clone());
            nodes.at(component->ownerNode())->addComponent(copy);
            bg2e::scene::Scene snapshot;
            snapshot.setSceneRoot(root);
            auto source = document()->root->scene();
            if (source && source->hasExplicitMainEnvironment())
            {
                auto selected = source->mainEnvironment();
                auto found = selected ? nodes.find(selected->ownerNode()) : nodes.end();
                snapshot.setMainEnvironment(found == nodes.end() ? nullptr : found->second->environment());
            }
            copy->loadResources(*_engine);
            copy->exportAssets();
            _status = "Environment capture exported to " + folder.string();
        }
        catch (const std::exception& error)
        {
            _status = error.what();
        }
    });
    requestSceneFrame();
}


void AppDelegate::render(const bg2e::draw::FrameContext& frame)
{
    if (commandFaulted())
    {
        return; // Do not record against an unrecovered scene/extraction.
    }
    DefaultRenderLoopDelegate::render(frame);
    if (!_baker || !_bakeContext || !_stage || !_stage->document().root ||
        _bakeSubmission)
    {
        return;
    }
    if (_stage->document().commands &&
        _stage->document().commands->history().documentState() != _bakeSourceState)
    {
        invalidateLightmapSources();
    }

    const auto progress = _baker->progress();
    if (progress.state != bg2e::bake::BakeState::Ready && progress.state != bg2e::bake::BakeState::Running)
    {
        return;
    }
    try
    {
        _bakeContext->prepareFrame(frame);
        _bakeSubmission = BakeSubmission{frame.frameSlot, frame.frameNumber};
        _baker->record({frame.commandBuffer, frame.frameSlot, frame.frameNumber, _bakeContext->sourceGeneration()});
    }
    catch (const std::exception& error)
    {
        _status = std::string("Bake recording failed: ") + error.what();
        if (_bakeContext && !_bakeSubmission)
        {
            stopLightmapBake(true);
        }
    }
}

void AppDelegate::retireBakeFrame()
{
    if (!_bakeSubmission || !_bakeContext)
    {
        return;
    }
    const auto submitted = *_bakeSubmission;
    _bakeSubmission.reset();
    try
    {
        _engine->device()->waitIdle();
        _bakeContext->completeFrame(submitted.slot, submitted.serial);
    }
    catch (const std::exception& error)
    {
        _status = std::string("Bake completion failed: ") + error.what();
    }

    try
    {
        if (_baker)
        {
            const auto progress = _baker->progress();
            if (progress.state == bg2e::bake::BakeState::Complete)
            {
                auto& target = _bakeTargets.at(_bakeTargetIndex);
                target.result = _baker->result();
                target.pixels = _baker->readPixels();
                _baker->cleanup();
                _baker.reset();
                ++_bakeTargetIndex;
                if (_bakeTargetIndex < _bakeTargets.size())
                {
                    bg2e::bake::LightmapBakerConfiguration configuration;
                    configuration.target = _bakeTargets[_bakeTargetIndex].snapshot;
                    configuration.settings = std::make_shared<bg2e::bake::LightmapSettings>(_bakeSettings);
                    _baker = _bakeContext->createBaker(std::move(configuration));
                    _bakeTarget = _bakeTargets[_bakeTargetIndex].node;
                    return;
                }
                setContinuousRendering(_wasContinuousRendering);
                requestSceneFrame();
                if (!_bakeApplyQueued)
                {
                    _bakeApplyQueued = true;
                    applyLightmapBake();
                }
            }
            else if (progress.state == bg2e::bake::BakeState::Invalidated ||
                progress.state == bg2e::bake::BakeState::Failed ||
                progress.state == bg2e::bake::BakeState::Cancelled)
            {
                setContinuousRendering(_wasContinuousRendering);
                requestSceneFrame();
                if (!progress.status.empty())
                {
                    _status = progress.status;
                }
            }
        }
    }
    catch (const std::exception& error)
    {
        stopLightmapBake(true);
        _status = std::string("Bake batch completion failed: ") + error.what();
    }
}

void AppDelegate::stopLightmapBake(bool cancelled)
{
    const bool hadContext = static_cast<bool>(_bakeContext);
    if (cancelled && _baker)
    {
        _baker->cancel();
    }
    retireBakeFrame();
    if (_baker)
    {
        try
        {
            if (cancelled)
            {
                _baker->cancel();
            }
            _baker->cleanup();
        }
        catch (const std::exception& error)
        {
            _status = std::string("Bake cleanup failed: ") + error.what();
        }
        _baker.reset();
    }
    if (_bakeContext)
    {
        try
        {
            _bakeContext->cleanup();
        }
        catch (const std::exception& error)
        {
            _status = std::string("Bake context cleanup failed: ") + error.what();
        }
        _bakeContext.reset();
    }
    _bakeResourceUses = {};
    if (hadContext)
    {
        setContinuousRendering(_wasContinuousRendering);
    }
    _bakeTarget.reset();
    _bakeTargets.clear();
    _bakeTargetIndex = 0;
    _bakeDocumentGeneration = 0;
    _bakeScene.reset();
    _bakeWarning.clear();
}

void AppDelegate::invalidateLightmapSources()
{
    if (_bakeContext)
    {
        _bakeWarning = "Warning: the document changed after this bake started. Baking uses the initial scene; "
            "the lightmaps may not match the current document.";
        _status = _bakeWarning;
    }
}

std::shared_ptr<bg2e::app::SafeUpdateToken> AppDelegate::regenerateUv2(std::weak_ptr<bg2e::scene::Node> target,
    const bg2e::geo::Uv2AtlasOptions& options,
    bg2e::app::Uv2SafeReload::CompletionCallback completion)
{
    if (!_stage || !document() || !document()->root || !document()->commands || commandFaulted())
    {
        if (completion)
        {
            completion({false, "Open a document before generating UV2"});
        }
        return {};
    }
    auto token = std::make_shared<bg2e::app::SafeUpdateToken>();
    const std::weak_ptr<bg2e::app::SafeUpdateToken> cancelled = token;
    const auto expected = document()->commands->history().documentState();
    auto node = target.lock();
    if (node && node->drawableInstance())
    {
        if (completion)
        {
            completion({false, "Generate UV2 on the shared geometry owner before baking this instance"});
        }
        return {};
    }
    auto drawable = node && node->drawable() ? node->drawable()->drawable() : nullptr;
    const auto raster = drawable ? std::weak_ptr<bg2e::draw::Drawable::DrawMesh>(drawable->drawMesh()) : std::weak_ptr<bg2e::draw::Drawable::DrawMesh>{};
    const auto weak = weak_from_this();
    auto valid = [weak, target, drawable = std::weak_ptr<bg2e::draw::Drawable>(drawable), raster, cancelled, expected]
    {
        auto owner = weak.lock();
        auto node = target.lock();
        auto mesh = drawable.lock();
        return !cancelled.expired() && owner && owner->document() && owner->document()->commands &&
            owner->document()->commands->history().documentState() == expected && node && owner->_stage->contains(node.get()) &&
            node->drawable() && node->drawable()->drawable() == mesh && mesh && mesh->drawMesh() == raster.lock();
    };
    auto delivered = std::make_shared<bool>(false);
    auto report = [completion, cancelled, delivered](const bg2e::app::Uv2RegenerationResult& result)
    {
        if (!cancelled.expired() && !*delivered)
        {
            *delivered = true;
            if (completion)
            {
                completion(result);
            }
        }
    };
    enqueueRendererUpdate(rendererGeneration(), [weak, target, options, valid, report, expected](auto&)
    {
        auto owner = weak.lock();
        if (!owner || !valid())
        {
            report({false, "UV2 job or source revision changed before generation"});
            return;
        }
        try
        {
            auto node = target.lock();
            if (node->getComponent<bg2e::scene::TextComponent>())
            {
                std::fprintf(stderr, "Text owns both quad UV sets; atlas regeneration is unavailable.\n");
                report({false, "Text owns its procedural quad UVs; edit material UV scale/sampling instead"});
                return;
            }
            auto drawable = node->drawable()->drawable();
            auto prepared = *drawable->mesh();
            bg2e::geo::GenerateUv2AtlasModifier modifier(&prepared, options);
            modifier.apply(); // CPU-only preparation; no live Drawable replacement.
            const auto atlas = modifier.result();
            bg2e::manipulation::SelectionItem item;
            item.node = node;
            item.drawable = std::dynamic_pointer_cast<bg2e::scene::DrawableComponent>(node->drawable()->shared_from_this());
            item.mesh = drawable;
            item.submesh = 0;
            auto action = std::make_unique<command::geometry::ReplaceGeometry>(owner->_stage, item, prepared,
                [weak]
                {
                    if (auto active = weak.lock())
                    {
                        active->invalidateLightmapSources();
                    }
                }, valid);
            command::Effects effects;
            effects.renderHistories = true;
            effects.selection = true;
            auto finished = [report, atlas](auto result)
            {
                const bool success = result.status == bg2e::app::CommandStatus::Applied || result.status == bg2e::app::CommandStatus::NoOp;
                report({success, std::string(result.message), atlas.width, atlas.height, atlas.chartCount, atlas.utilization});
            };
            owner->document()->commands->submit(std::move(action), command::Boundary::Conservative, effects,
                [weak, generation = expected.generation]
                {
                    auto active = weak.lock();
                    return active && active->document() && active->document()->generation == generation;
                }, finished, bg2e::app::CommandOrigin::PreparedResult);
            owner->document()->commands->pump();
            owner->requestSceneFrame();
        }
        catch (const std::exception& error)
        {
            report({false, error.what()});
        }
    }, [report]
    {
        report({false, "Renderer changed before UV2 generation"});
    });
    requestSceneFrame();
    return token;
}

void AppDelegate::startLightmapBake(std::weak_ptr<bg2e::scene::Node> target,
    const bg2e::bake::LightmapSettings& settings)
{
    startLightmapTargets({std::move(target)}, settings);
}

void AppDelegate::startLightmapBatch(bool wholeScene, const bg2e::bake::LightmapSettings& settings)
{
    std::vector<std::weak_ptr<bg2e::scene::Node>> targets;
    std::set<bg2e::scene::Node*> seen;
    std::function<void(const std::shared_ptr<bg2e::scene::Node>&)> collect;
    collect = [&](const auto& node)
    {
        if (!node || node->disabled() || !seen.insert(node.get()).second)
        {
            return;
        }
        if (auto component = node->drawableRender(); component && (node->drawable() || node->drawableInstance()) &&
            component->isSceneGeometry() && component->geometry())
        {
            targets.push_back(node);
        }
        for (const auto& child : node->children())
        {
            collect(child);
        }
    };
    if (wholeScene && document())
    {
        collect(document()->root);
    }
    else if (_selection)
    {
        for (const auto& node : _selection->selectedNodes())
        {
            collect(node.lock());
        }
    }
    startLightmapTargets(std::move(targets), settings);
}

void AppDelegate::startLightmapTargets(std::vector<std::weak_ptr<bg2e::scene::Node>> targets,
    const bg2e::bake::LightmapSettings& settings)
{
    if (!_stage || !document() || !document()->root || !document()->commands || commandFaulted() || targets.empty())
    {
        _status = "Select at least one document drawable before starting a lightmap bake";
        return;
    }
    const auto generation = document()->generation;
    const auto weak = weak_from_this();
    enqueueRendererUpdate(rendererGeneration(),
        [weak, targets = std::move(targets), generation, settings](bg2e::draw::Renderer& renderer)
        {
            auto owner = weak.lock();
            auto node = targets.front().lock();
            if (!owner || !node || !owner->_stage || !owner->document() ||
                owner->document()->generation != generation || !owner->_stage->contains(node.get()))
            {
                return;
            }
            const bool wasContinuous = owner->_bakeContext
                ? owner->_wasContinuousRendering : owner->continuousRendering();
            owner->stopLightmapBake(true);
            auto resourceUses = bg2e::scene::retainDrawableResources(*owner->document()->root,
                bg2e::draw::DrawableUse::Job, "composer-lightmap-job");
            if (!resourceUses.diagnostic.ok())
            {
                owner->_status = resourceUses.diagnostic.message;
                return;
            }
            owner->_bakeResourceUses = std::move(resourceUses);
            owner->_bakeApplyQueued = false;
            owner->_wasContinuousRendering = wasContinuous;
            try
            {
                std::string warnings;
                std::unordered_map<bg2e::scene::Node*, std::shared_ptr<bg2e::scene::Node>> snapshots;
                auto snapshotRoot = snapshotBakeNode(owner->document()->root, snapshots, warnings);
                if (snapshotRoot->transform())
                {
                    snapshotRoot->transform()->setMatrix(owner->document()->root->worldMatrix());
                }
                else
                {
                    snapshotRoot->addComponent(std::make_shared<bg2e::scene::TransformComponent>(
                        owner->document()->root->worldMatrix()));
                }
                owner->_bakeScene = std::make_shared<bg2e::scene::Scene>();
                owner->_bakeScene->setSceneRoot(snapshotRoot);
                auto* sourceScene = owner->document()->root->scene();
                if (sourceScene && sourceScene->hasExplicitMainEnvironment())
                {
                    auto* selected = sourceScene->mainEnvironment();
                    auto found = selected ? snapshots.find(selected->ownerNode()) : snapshots.end();
                    owner->_bakeScene->setMainEnvironment(found != snapshots.end()
                        ? found->second->environment() : nullptr);
                }
                for (const auto& weakTarget : targets)
                {
                    auto target = weakTarget.lock();
                    auto component = target ? target->drawableRender() : nullptr;
                    auto drawable = component ? bakeResource(*component) : nullptr;
                    if (!target || !owner->_stage->contains(target.get()) || !drawable || (!target->drawable() && !target->drawableInstance()) ||
                        !component->isSceneGeometry() || !component->resourcesLoaded())
                    {
                        throw std::logic_error("A batch target is no longer loaded in this document");
                    }
                    const auto validation = bg2e::geo::UvAtlasValidator::validate(*drawable->mesh(), 1,
                        bg2e::geo::UvAtlasOverlapPolicy::Warn);
                    if (!validation.valid)
                    {
                        throw std::invalid_argument(target->name() + ": " + validation.message);
                    }
                    if (!validation.warning.empty())
                    {
                        warnings += " Warning: " + target->name() + ": " + validation.warning;
                    }
                    auto snapshot = snapshots.find(target.get());
                    if (snapshot == snapshots.end() || snapshot->second->disabled() || !snapshot->second->drawableRender())
                    {
                        throw std::invalid_argument(target->name() + ": bake target or ancestor is disabled");
                    }
                    BakeTarget job;
                    job.node = target;
                    job.renderable = std::dynamic_pointer_cast<bg2e::scene::DrawableRenderComponent>(component->shared_from_this());
                    job.resourceIdentity = component->geometryIdentity();
                    job.geometryVersion = drawable->geometryVersion();
                    job.snapshot = snapshot->second;
                    owner->_bakeTargets.push_back(std::move(job));
                }
                owner->_bakeSettings = settings;
                bg2e::bake::BakerContextConfiguration contextConfiguration;
                contextConfiguration.device = owner->_engine->device();
                contextConfiguration.backend = owner->_engine->backendType();
                contextConfiguration.frameSlots = owner->_engine->frameSlotCount();
                contextConfiguration.sceneRoot = snapshotRoot;
                if (auto deferred = dynamic_cast<bg2e::draw::RendererDeferred*>(&renderer);
                    deferred && deferred->environmentGenerator())
                {
                    contextConfiguration.environment = deferred->environmentGenerator()->resources();
                }
                owner->_bakeContext = std::make_shared<bg2e::bake::IntegratedBakerContext>(
                    *owner->_engine, std::move(contextConfiguration));
                bg2e::bake::LightmapBakerConfiguration bakerConfiguration;
                bakerConfiguration.target = owner->_bakeTargets.front().snapshot;
                bakerConfiguration.settings = std::make_shared<bg2e::bake::LightmapSettings>(settings);
                owner->_baker = owner->_bakeContext->createBaker(std::move(bakerConfiguration));
                owner->_bakeTarget = node;
                owner->_bakeDocumentGeneration = generation;
                owner->_bakeSourceState = owner->document()->commands->history().documentState();
                ++owner->_bakeJobToken;
                owner->setContinuousRendering(true);
                renderer.invalidateHistories();
                owner->_bakeWarning = warnings;
                owner->_status = "Lightmap bake started" + warnings;
            }
            catch (const std::exception& error)
            {
                owner->stopLightmapBake(true);
                owner->_status = std::string("Could not start lightmap bake: ") + error.what();
            }
        });
}

void AppDelegate::cancelLightmapBake()
{
    const auto weak = weak_from_this();
    enqueueRendererUpdate(rendererGeneration(), [weak](bg2e::draw::Renderer&)
    {
        if (auto owner = weak.lock())
        {
            owner->stopLightmapBake(true);
            owner->_status = "Lightmap bake cancelled";
        }
    });
}

bool AppDelegate::lightmapBakeActive() const
{
    if (!_baker)
    {
        return false;
    }
    const auto state = _baker->progress().state;
    return state == bg2e::bake::BakeState::Ready || state == bg2e::bake::BakeState::Running;
}

bg2e::bake::BakeProgress AppDelegate::lightmapBakeProgress() const
{
    if (_baker)
    {
        auto progress = _baker->progress();
        progress.status = "Target " + std::to_string(_bakeTargetIndex + 1) + " / " +
            std::to_string(_bakeTargets.size()) + ": " + progress.status;
        if (!_bakeWarning.empty())
        {
            progress.status += " " + _bakeWarning;
        }
        return progress;
    }
    if (!_bakeTargets.empty() && _bakeTargetIndex == _bakeTargets.size())
    {
        auto status = _status;
        if (!_bakeWarning.empty() && status.find(_bakeWarning) == std::string::npos)
        {
            status += " " + _bakeWarning;
        }
        return {bg2e::bake::BakeState::Complete, 0, 0, 0, 0, std::move(status)};
    }
    auto* selected = _selection ? _selection->selectedNode() : nullptr;
    if (selected && lightmapResult(selected->shared_from_this()))
    {
        return {bg2e::bake::BakeState::Complete, 0, 0, 0, 0, _status};
    }
    return {bg2e::bake::BakeState::Ready, 0, 0, 0, 0, _status};
}

std::optional<bg2e::bake::LightmapResult> AppDelegate::lightmapResult(
    const std::shared_ptr<bg2e::scene::Node>& target) const
{
    if (target)
    {
        if (document() && document()->generation == _bakeDocumentGeneration)
        {
            for (const auto& job : _bakeTargets)
            {
                if (job.node.lock() == target && job.result)
                {
                    return job.result;
                }
            }
        }
        if (!document() || !_stage->contains(target.get()) || !target->drawableRender())
        {
            return std::nullopt;
        }
        auto* drawable = target->drawableRender();
        if (!drawable || !drawable->resourcesLoaded() || !drawable->submeshesCount())
        {
            return std::nullopt;
        }
        auto material = drawable->drawMaterial(0);
        const auto mode = material->materialAttributes().indirectTextureMode();
        if (mode == bg2e::base::MaterialAttributes::IndirectTextureMode::AmbientOcclusion)
        {
            return std::nullopt;
        }
        bg2e::bake::LightmapResult result;
        if (!material->aoTexture() || !material->aoTexture()->imageResource())
        {
            return std::nullopt;
        }
        result.image = material->aoTexture()->imageResource();
        result.extent = result.image->size();
        result.uvSet = material->materialAttributes().aoUVSet();
        result.mode = mode == bg2e::base::MaterialAttributes::IndirectTextureMode::BakedAmbientOcclusion
            ? bg2e::bake::LightmapMode::RTAO : bg2e::bake::LightmapMode::RTGI;
        return result; // Derived from the authored binding, including undo/redo.
    }
    if (!_baker)
    {
        auto* selected = _selection ? _selection->selectedNode() : nullptr;
        return selected ? lightmapResult(selected->shared_from_this()) : std::nullopt;
    }
    return _baker->result();
}

void AppDelegate::applyLightmapBake()
{
    if (_bakeTargets.empty() || _bakeTargetIndex != _bakeTargets.size() || !_stage || !_stage->document().root)
    {
        return;
    }
    const auto generation = _bakeDocumentGeneration;
    const auto jobToken = _bakeJobToken;
    const auto weak = weak_from_this();
    const auto context = std::weak_ptr<bg2e::bake::IntegratedBakerContext>(_bakeContext);
    enqueueRendererUpdate(rendererGeneration(), [weak, generation, context, jobToken](bg2e::draw::Renderer&)
    {
        auto owner = weak.lock();
        if (!owner || !owner->_bakeContext || owner->_bakeContext != context.lock() || !owner->_stage || !owner->document() ||
            owner->document()->generation != generation || owner->_bakeTargets.empty() ||
            owner->_bakeTargetIndex != owner->_bakeTargets.size())
        {
            if (owner)
            {
                owner->_status = "Warning: baking completed, but the destination document changed. Results are retained.";
            }
            return;
        }
        if (owner->_bakeJobToken != jobToken)
        {
            owner->_status = "Completed lightmap source revision changed";
            return;
        }
        std::vector<std::shared_ptr<GeneratedImageSource>> sources;
        try
        {
            // Prepare every filesystem source and GPU texture before mutating
            // any receiver. All results were captured against the same scene.
            std::vector<std::shared_ptr<bg2e::draw::Texture>> textures;
            for (const auto& job : owner->_bakeTargets)
            {
                auto target = job.node.lock();
                auto component = target ? target->drawableRender() : nullptr;
                const auto resource = component ? bakeResource(*component) : nullptr;
                if (!target || !owner->_stage->contains(target.get()) || component != job.renderable.get() || !resource ||
                    component->geometryIdentity() != job.resourceIdentity || resource->geometryVersion() != job.geometryVersion ||
                    !component->resourcesLoaded() || !job.result || !job.pixels)
                {
                    owner->_bakeWarning = "Warning: baking completed, but a destination was removed or replaced. "
                        "Results are retained without automatic application.";
                    owner->_status = owner->_bakeWarning;
                    return;
                }
                const auto& result = job.result;
                if (result->sourceGeneration != owner->_bakeContext->sourceGeneration())
                {
                    throw std::logic_error("Completed lightmap context sources changed");
                }
                // Keep an authored filesystem source alive after the baker is released.
                // Saving the document then copies this source with its other textures.
                static std::atomic_uint64_t counter{0};
                auto source = std::make_shared<GeneratedImageSource>();
                std::filesystem::path directory;
                do
                {
                    directory = std::filesystem::temp_directory_path() /
                        ("bg2e_draw_bg2e_composer_lightmap_" + std::to_string(
                            std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
                            std::to_string(++counter));
                }
                while (!std::filesystem::create_directory(directory));
                source->directory = std::move(directory);
                sources.push_back(source);
                const auto& retainedDirectory = source->directory;
                const auto& pixels = *job.pixels;
                if (pixels.format == bg2e::bake::LightmapPixelFormat::RGB32F)
                {
                    for (const auto value : std::get<std::vector<float>>(pixels.rgb))
                    {
                        if (!std::isfinite(value) || value < 0.0f || value > 65504.0f)
                        {
                            throw std::range_error("HDR lightmap exceeds the finite half-float display range");
                        }
                    }
                }
                const auto path = retainedDirectory / (retainedDirectory.filename().string() + (pixels.format == bg2e::bake::LightmapPixelFormat::RGB8
                    ? ".png" : ".hdr"));
                if (pixels.format == bg2e::bake::LightmapPixelFormat::RGB8)
                {
                    const auto& rgb = std::get<std::vector<uint8_t>>(pixels.rgb);
                    bg2e::db::saveImage(path, rgb.data(), pixels.width, pixels.height, 3);
                }
                else
                {
                    // Preserve HDR multipliers instead of clamping them into PNG.
                    const auto& rgb = std::get<std::vector<float>>(pixels.rgb);
                    bg2e::db::saveImage(path, rgb.data(), pixels.width, pixels.height, 3);
                }
                auto settings = std::make_shared<bg2e::base::Texture>(path);
                settings->retainSource(source, std::filesystem::file_size(path));
                settings->setColorType(bg2e::base::Color::TypeLinear);
                settings->setUseMipmaps(false);
                settings->setAddressMode(bg2e::base::Texture::AddressModeClampToEdge);
                const auto filtering = owner->_engine->device()->formatCapabilities(result->image->pixelFormat()).linearFiltering
                    ? bg2e::base::Texture::FilterLinear : bg2e::base::Texture::FilterNearest;
                settings->setMinFilter(filtering);
                settings->setMagFilter(filtering);
                auto texture = std::make_shared<bg2e::draw::Texture>(owner->_engine);
                texture->load(settings);
                textures.push_back(std::move(texture));
            }
            // Preview the same RGB8/exposure or HDR conversion that will be applied.
            for (size_t index = 0; index < owner->_bakeTargets.size(); ++index)
            {
                owner->_bakeTargets[index].result->image = textures[index]->imageResource();
            }
            std::vector<command::material::PreparedMaterial> prepared;
            for (size_t index = 0; index < owner->_bakeTargets.size(); ++index)
            {
                const auto& job = owner->_bakeTargets[index];
                const auto& result = job.result;
                const auto& texture = textures[index];
                const auto& drawable = job.renderable;
                for (uint32_t submesh = 0; submesh < drawable->submeshesCount(); ++submesh)
                {
                    command::material::PreparedMaterial value;
                    value.target = bg2e::manipulation::SelectionItem::forRenderable(*job.node.lock(), *drawable, submesh);
                    value.material = drawable->drawMaterial(submesh)->snapshot();
                    value.material->setTexture(bg2e::draw::TextureSlot::AmbientOcclusion, texture);
                    value.definition = bg2e::draw::cloneMaterialAttributes(*value.target.lockMaterialDefinition());
                    value.definition.setAoTexture(bg2e::draw::cloneTextureSettings(*texture->base()));
                    const auto mode = result->mode == bg2e::bake::LightmapMode::RTAO
                        ? bg2e::base::MaterialAttributes::IndirectTextureMode::BakedAmbientOcclusion
                        : bg2e::base::MaterialAttributes::IndirectTextureMode::BakedGlobalIllumination;
                    for (auto* attributes : {&value.material->materialAttributes(), &value.definition})
                    {
                        attributes->setAoUVSet(result->uvSet);
                        attributes->setAoScale(glm::vec2{1.0f});
                        attributes->setIndirectTextureMode(mode);
                    }
                    prepared.push_back(std::move(value));
                }
            }
            auto valid = [weak, generation, jobToken, context]
            {
                auto active = weak.lock();
                return active && active->document() && active->document()->commands &&
                    active->document()->generation == generation &&
                    active->_bakeJobToken == jobToken && active->_bakeContext == context.lock() && active->_bakeContext;
            };
            auto action = std::make_unique<command::material::EditMaterials>(owner->_stage, prepared, valid);
            command::Effects effects;
            effects.renderHistories = true;
            auto finished = [weak](auto result)
            {
                if (auto active = weak.lock())
                {
                    active->_status = result.status == bg2e::app::CommandStatus::Applied
                        ? "Lightmaps applied; save the scene to publish resources" : std::string(result.message);
                    if (!active->_bakeWarning.empty())
                    {
                        active->_status += " " + active->_bakeWarning;
                    }
                }
            };
            auto admitted = owner->document()->commands->submit(std::move(action), command::Boundary::Conservative, effects,
                [weak, generation]
                {
                    auto active = weak.lock();
                    return active && active->document() && active->document()->generation == generation;
                }, finished, bg2e::app::CommandOrigin::PreparedResult);
            if (!admitted.accepted())
            {
                throw std::runtime_error(std::string(admitted.message));
            }
            owner->document()->commands->pump();
            owner->requestSceneFrame();
        }
        catch (const std::exception& error)
        {
            owner->_status = std::string("Lightmap preparation failed; receivers are unchanged: ") + error.what();
        }
    });
}

}
