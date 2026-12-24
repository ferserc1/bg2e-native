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

#include "AppDelegate.hpp"

#include <bg2e/app/FileDialog.hpp>
#include <bg2e/app/MessageBox.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/db/scene.hpp>
#include <bg2e/db/drawable_cache.hpp>
#include <bg2e/scene/drawable_resources.hpp>

#include <cmath>
#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>
#include <bg2e/db/scene_path.hpp>

namespace bg2e_composer {
namespace {

bg2e::db::SceneResourceProtection resourceProtection(const bg2e::scene::Node& root,
    const std::shared_ptr<bg2e::draw::MaterialBase>& clipboard,
    std::vector<std::shared_ptr<bg2e::draw::DrawableCache>>& contexts)
{
    bg2e::scene::collectDrawableCacheContexts(root, contexts);
    bg2e::db::SceneResourceProtection result;
    for (const auto& cache : contexts)
    {
        if (!cache->active())
        {
            throw std::runtime_error("A reviewed drawable context is no longer active");
        }
        result.cacheGenerations.emplace(cache->scopeIdentity(), cache->contentGeneration());
        const auto dependencies = cache->dependencies();
        result.roots.files.insert(result.roots.files.end(), dependencies.files.begin(), dependencies.files.end());
        result.roots.models.insert(result.roots.models.end(), dependencies.models.begin(), dependencies.models.end());
        result.roots.warnings.insert(result.roots.warnings.end(), dependencies.warnings.begin(), dependencies.warnings.end());
    }
    if (clipboard)
    {
        bg2e::draw::DrawableDependencies dependencies;
        bg2e::draw::appendMaterialDependencies(clipboard->materialAttributes(), dependencies);
        result.roots.files.insert(result.roots.files.end(), dependencies.files.begin(), dependencies.files.end());
    }
    const auto canonicalize = [](auto& values)
    {
        std::sort(values.begin(), values.end());
        values.erase(std::unique(values.begin(), values.end()), values.end());
    };
    canonicalize(result.roots.files);
    canonicalize(result.roots.models);
    canonicalize(result.roots.warnings);
    return result;
}


void carryProtection(const bg2e::db::SceneResourceProtection& reviewed, bg2e::db::SceneResourceProtection& current)
{
    // Retiring history/clipboard must not enlarge the confirmed deletion list.
    current.roots.files.insert(current.roots.files.end(), reviewed.roots.files.begin(), reviewed.roots.files.end());
    current.roots.models.insert(current.roots.models.end(), reviewed.roots.models.begin(), reviewed.roots.models.end());
    current.roots.warnings.insert(current.roots.warnings.end(), reviewed.roots.warnings.begin(), reviewed.roots.warnings.end());
    const auto deduplicate = [](auto& values)
    {
        std::sort(values.begin(), values.end());
        values.erase(std::unique(values.begin(), values.end()), values.end());
    };
    deduplicate(current.roots.files);
    deduplicate(current.roots.models);
    deduplicate(current.roots.warnings);
}

}


void AppDelegate::finishSceneResourceLoad()
{
    _sceneResourceLoad = false;
    if (std::exchange(_resumeAfterResourceLoad, false))
    {
        bg2e::app::MainLoop::current()->resumeScene();
    }
}

void AppDelegate::asyncLoadGuarded(std::function<void(bg2e::ui::Loader*)> loadFn,
    glm::vec4 clearColor, std::function<void(std::exception_ptr)> onComplete)
{
    if (sceneLoading())
    {
        throw std::logic_error("A scene load is already running");
    }
    _asyncLoadInProgress = true;
    try
    {
        bg2e::app::MainLoop::current()->asyncLoad(std::move(loadFn), clearColor,
            [weak = weak_from_this(), complete = std::move(onComplete)](std::exception_ptr error)
            {
                if (auto owner = weak.lock())
                {
                    owner->_asyncLoadInProgress = false;
                    if (complete)
                    {
                        complete(error);
                    }
                }
            });
    }
    catch (...)
    {
        _asyncLoadInProgress = false;
        throw;
    }
}

void AppDelegate::newDocument()
{
    if (!_stage || _pendingIo || sceneLoading())
    {
        return;
    }
    PendingIo operation;
    operation.kind = PendingIo::Kind::New;
    _pendingIo = std::move(operation);
    requestSceneFrame();
}

void AppDelegate::importDocument(const std::filesystem::path& path, float unitsScale, bool sourceIsZUp)
{
    if (sceneLoading())
    {
        return;
    }
    ImportRequest request;
    request.filePath = path;
    request.fileName = path.filename().string();
    request.unitsScale = unitsScale;
    request.coordinateSystem = sourceIsZUp ? ImportCoordinateSystem::ZUp : ImportCoordinateSystem::YUp;
    request.documentGeneration = document() ? document()->generation : 0;
    enqueueImport(std::move(request));
}

void AppDelegate::exportSelectedModels()
{
    if (!_stage || !_selection || _pendingIo || sceneLoading())
    {
        return;
    }
    PendingIo operation;
    operation.kind = PendingIo::Kind::Export;
    operation.generation = document()->generation;
    std::set<bg2e::scene::Node*> seen;
    for (const auto& weak : _selection->selectedNodes())
    {
        if (auto node = weak.lock(); node && _stage->contains(node.get()) && seen.insert(node.get()).second)
        {
            operation.targets.push_back(node);
        }
    }
    if (operation.targets.empty())
    {
        _status = "Select at least one model node to export";
        return;
    }
    operation.batch = operation.targets.size() > 1;
    operation.path = operation.batch ? bg2e::app::FileDialog::getPickFolderPath() :
        bg2e::app::FileDialog::getSaveFilePath({{"BG2 model", "bg2"}});
    if (operation.path.empty())
    {
        return;
    }
    if (!operation.batch && !operation.path.has_extension())
    {
        operation.path += ".bg2";
    }
    _pendingIo = std::move(operation);
    requestSceneFrame();
}

bool AppDelegate::saveBeforeReplace()
{
    if (!document()->dirty)
    {
        return true;
    }
    using Box = bg2e::app::MessageBox;
    const auto choice = Box::showWarning("Unsaved scene", "Save changes before replacing this scene?",
        {{0, "Cancel", Box::Esc}, {1, "Discard"}, {2, "Save", Box::Return}});
    if (choice == 1)
    {
        return true;
    }
    if (choice != 2)
    {
        return false;
    }
    const auto path = document()->savePath.empty() ? chooseSavePath() : document()->savePath;
    if (path.empty())
    {
        return false;
    }
    const bool saved = _stage->save(path, document()->savePath.empty());
    sampleNavigation(false);
    return saved; // Cancellation/failure prevents replacement.
}

bool AppDelegate::sceneResourceOperationAvailable() const
{
    return document() && document()->commands && !_pendingIo && !sceneLoading() &&
        !_imports.busy() && !_importPublicationPending && !lightmapBakeActive() && !commandFaulted();
}

const bg2e::db::SceneResourceAnalysis* AppDelegate::sceneResourceAnalysis() const
{
    const auto* doc = document();
    if (!_resourceAnalysis || !doc || !doc->commands || doc->dirty ||
        doc->commands->pending() || doc->commands->history().transactionActive() ||
        doc->generation != _resourceAnalysisGeneration || doc->savePath != _resourceAnalysisSavePath ||
        doc->commands->history().documentState() != _resourceAnalysisState)
    {
        return nullptr;
    }
    if (_resourceAnalysisContexts.size() != _resourceAnalysis->protection.cacheGenerations.size())
    {
        return nullptr;
    }
    for (const auto& weak : _resourceAnalysisContexts)
    {
        const auto cache = weak.lock();
        if (!cache || !cache->active())
        {
            return nullptr;
        }
        const auto found = _resourceAnalysis->protection.cacheGenerations.find(cache->scopeIdentity());
        if (found == _resourceAnalysis->protection.cacheGenerations.end() || found->second != cache->contentGeneration())
        {
            return nullptr;
        }
    }
    return &*_resourceAnalysis;
}

void AppDelegate::analyzeSceneResources()
{
    if (!sceneResourceOperationAvailable())
    {
        return;
    }
    PendingIo operation;
    operation.kind = PendingIo::Kind::AnalyzeResources;
    operation.generation = document()->generation;
    _pendingIo = std::move(operation);
    _resourceAnalysis.reset();
    requestSceneFrame();
}

void AppDelegate::cleanupSceneResources(bool ignoreWarnings)
{
    if (!sceneResourceOperationAvailable() || !sceneResourceAnalysis())
    {
        return;
    }
    PendingIo operation;
    operation.kind = PendingIo::Kind::CleanupResources;
    operation.generation = document()->generation;
    operation.ignoreResourceWarnings = ignoreWarnings;
    _pendingIo = std::move(operation);
    requestSceneFrame();
}

void AppDelegate::processDocumentIo()
{
    if (!_pendingIo || !_stage || _asyncLoadInProgress)
    {
        return;
    }
    auto operation = std::move(*_pendingIo);
    _pendingIo.reset();
    std::shared_ptr<bg2e::scene::Node> candidate;
    bool published = false;
    bool saveAttempted = false;
    try
    {
        using Kind = PendingIo::Kind;
        if (operation.kind == Kind::CancelVolume)
        {
            if (volumeSessionActive() && document()->generation == operation.generation)
            {
                endVolumeSession();
                _status = "Volume changes discarded";
                requestSceneFrame();
            }
            return;
        }
        if (operation.saveVolume || operation.kind == Kind::ApplyVolume)
        {
            finishVolumePublication(operation);
            return;
        }
        const bool replacing = operation.kind == Kind::Open || operation.kind == Kind::New;
        if (replacing)
        {
            endVolumeSession();
        }
        const bool settled = flushDocumentCommands(true, replacing || operation.kind == Kind::Save);
        if (!settled)
        {
            if (operation.kind == Kind::Save)
            {
                _resourceAnalysis.reset();
                saveAttempted = true;
                _stage->save(operation.path, operation.destinationConfirmed, true);
                _status = "Recovery save attempted; document remains open and modified";
            }
            else
            {
                bg2e::app::MessageBox::showWarning("Scene operation could not finish", _status);
            }
            return;
        }
        if (operation.kind == Kind::ExportPrefab)
        {
            const auto selected = selectedSceneBranches();
            auto source = operation.targets.size() == 1 ? operation.targets.front().lock() : nullptr;
            if (!source || operation.generation != document()->generation ||
                selected.size() != 1 || selected.front().lock() != source)
            {
                _status = "Prefab export cancelled because the selection or document changed";
                return;
            }
            startPrefabExport(std::move(source), std::move(operation.path));
            return;
        }
        if (operation.resourceCleanupPlan && (commandFaulted() || !sceneResourceAnalysis()))
        {
            throw std::runtime_error("The scene changed. Save and analyze resources again before cleanup.");
        }
        if (operation.kind != Kind::Save)
        {
            _engine->device()->waitIdle();
        }
        if (operation.kind == Kind::LoadDrawable || operation.kind == Kind::UnloadDrawable)
        {
            if (operation.generation != document()->generation || _imports.busy() || _importPublicationPending || lightmapBakeActive())
            {
                throw std::runtime_error("The drawable request belongs to a replaced or busy document");
            }
            if (operation.kind == Kind::LoadDrawable)
            {
                auto cache = document()->root->drawableCacheContext();
                if (!cache || !cache->active())
                {
                    cache = _engine->createDrawableCache();
                    document()->root->setDrawableCacheContext(cache);
                }
                const auto loaded = bg2e::db::loadCachedDrawableBg2(operation.path, *cache);
                if (!loaded)
                {
                    throw std::runtime_error(loaded.diagnostic.message);
                }
                _lastLoadedDrawable = loaded.handle;
                _status = "Drawable resident: " + operation.path.filename().string();
            }
            else
            {
                const auto cache = operation.drawable.context();
                if (!cache || &cache->engine() != _engine)
                {
                    throw std::runtime_error("The drawable resource is no longer available in this engine");
                }
                const auto unloaded = cache->unload(operation.drawable);
                if (!unloaded)
                {
                    throw std::runtime_error(unloaded.diagnostic.message);
                }
                _status = "Unused drawable unloaded";
            }
            _resourceAnalysis.reset();
            _resourceAnalysisContexts.clear();
            // Residency changes deliberately do not create commands or modify
            // document dirty state. Logical unload guards are checked again here.
            return;
        }
        if (operation.kind == Kind::AnalyzeResources || operation.kind == Kind::CleanupResources)
        {
            if (operation.generation != document()->generation || _imports.busy() || _importPublicationPending)
            {
                throw std::runtime_error("The scene changed or an import is pending; analyze resources again.");
            }
            _stage->synchronizeDirty();
            if (operation.kind == Kind::AnalyzeResources)
            {
                _resourceAnalysis.reset();
                if (document()->dirty || document()->savePath.empty())
                {
                    const auto path = document()->savePath.empty() ? chooseSavePath() : document()->savePath;
                    if (path.empty() || !_stage->save(path, document()->savePath.empty()))
                    {
                        _status = "Resource analysis cancelled: save the scene first";
                        return;
                    }
                    sampleNavigation(false);
                }
                if (document()->dirty || document()->savePath.empty())
                {
                    throw std::runtime_error("Save the scene before analyzing its resources.");
                }
                std::vector<std::shared_ptr<bg2e::draw::DrawableCache>> contexts;
                const auto protection = resourceProtection(*document()->root, _clipboard, contexts);
                _resourceAnalysis = bg2e::db::SceneResourceManager::analyze(document()->savePath, protection);
                _resourceAnalysisContexts.assign(contexts.begin(), contexts.end());
                _resourceAnalysisSavePath = document()->savePath;
                _resourceAnalysisGeneration = document()->generation;
                _resourceAnalysisState = document()->commands->history().documentState();
                _status = "Scene resources analyzed";
            }
            else
            {
                const auto* analysis = sceneResourceAnalysis();
                if (!analysis)
                {
                    _resourceAnalysis.reset();
                    throw std::runtime_error("The scene changed. Save and analyze resources again.");
                }
                const auto protection = resourceProtection(*document()->root, _clipboard, operation.resourceCleanupContexts);
                operation.resourceCleanupPlan = bg2e::db::SceneResourceManager::createCleanupPlan(*analysis,
                    protection, operation.ignoreResourceWarnings);
                // Complete saves deliberately restore authored live source paths.
                // Reload the persisted snapshot transactionally before removing any
                // old source, so future saves use only the surviving packaged files.
                // Successful adoption retires the previous undo/redo and clipboard.
                operation.kind = Kind::Open;
                operation.path = document()->savePath;
                operation.replacementConfirmed = true;
                _pendingIo = std::move(operation);
                _status = "Reloading saved scene before resource cleanup...";
                requestSceneFrame();
            }
            return;
        }
        if (operation.kind == Kind::Save)
        {
            _resourceAnalysis.reset();
            saveAttempted = true;
            const bool saved = _stage->save(operation.path, operation.destinationConfirmed);
            sampleNavigation(false);
            _status = saved ? "Saved " + document()->savePath.filename().string() : "Scene save incomplete or cancelled; document retained";
            return;
        }
        if (operation.kind == Kind::Export)
        {
            if (operation.generation != document()->generation)
            {
                throw std::runtime_error("Export request belongs to a replaced scene");
            }
            std::vector<std::shared_ptr<bg2e::scene::Node>> targets;
            for (const auto& weak : operation.targets)
            {
                auto node = weak.lock();
                if (!node || !_stage->contains(node.get()))
                {
                    throw std::runtime_error("An export target was removed");
                }
                targets.push_back(std::move(node));
            }
            _status = _stage->exportModels(targets, operation.path, operation.batch) ?
                "Exported selected models" : "Model export failed (see log)";
            return;
        }
        // Do not allocate GPU resources for a replacement before the dirty prompt.
        if (!operation.replacementConfirmed && !saveBeforeReplace())
        {
            _status = "Scene replacement cancelled";
            return;
        }
        if (operation.kind == Kind::Open && !operation.schema)
        {
            // Read/parse detached JSON on the worker. Component factories, GPU
            // realization and graph publication remain at the stopped main boundary.
            auto path = std::filesystem::absolute(operation.path).lexically_normal();
            if (std::filesystem::is_directory(path))
            {
                path = bg2e::db::resolveSceneLoadPath(path);
            }
            auto extension = path.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            });
            if (extension == ".json" || extension == ".bg2scene" || extension == ".bg2e" || extension == ".vitscnj")
            {
                cancelImports();
                operation.path = path;
                operation.generation = document()->generation;
                operation.replacementConfirmed = true;
                auto schema = std::make_shared<std::shared_ptr<bg2e::json::JsonNode>>();
                asyncLoadGuarded([path, schema](bg2e::ui::Loader* loader)
                {
                    loader->setProgress(0);
                    loader->setMessage("Reading scene: " + path.filename().string());
                    *schema = bg2e::db::readSceneDocument(path);
                    loader->setProgress(1);
                    loader->setMessage("Preparing scene resources...");
                }, {0, 0, 0, 1},
                [weak = weak_from_this(), operation = std::move(operation), schema](std::exception_ptr error) mutable
                {
                    auto owner = weak.lock();
                    if (!owner)
                    {
                        return;
                    }
                    try
                    {
                        if (error)
                        {
                            std::rethrow_exception(error);
                        }
                        if (!owner->document() || owner->document()->generation != operation.generation)
                        {
                            throw std::runtime_error("Scene load belongs to a replaced document");
                        }
                        operation.schema = std::move(*schema);
                        owner->_pendingIo = std::move(operation);
                        owner->_sceneResourceLoad = true;
                        owner->_sceneLoader.setProgress(0);
                        owner->_sceneLoader.setMessage("Preparing scene resources...");
                        auto* loop = bg2e::app::MainLoop::current();
                        owner->_resumeAfterResourceLoad = !loop->isScenePaused();
                        if (owner->_resumeAfterResourceLoad)
                        {
                            loop->pauseScene();
                        }
                        owner->_status = "Preparing scene resources...";
                    }
                    catch (const std::exception& failure)
                    {
                        owner->_status = std::string("Scene operation failed: ") + failure.what();
                        bg2e::app::MessageBox::showWarning("Scene operation failed", owner->_status,
                            {{0, "OK", bg2e::app::MessageBox::Return}});
                    }
                    owner->requestSceneFrame();
                });
                return;
            }
        }
        if (operation.schema)
        {
            candidate = operation.candidate;
            if (!candidate)
            {
                candidate = _stage->load(operation.path, operation.schema, false);
                operation.candidate = candidate;
                // Own a registry across incremental component loads. All font
                // declarations must be ready before the first text resource.
                if (!candidate->drawableCacheContext())
                {
                    candidate->setDrawableCacheContext(_engine->createDrawableCache());
                }
                operation.resourceScene = std::make_shared<bg2e::scene::Scene>();
                operation.resourceScene->setSceneRoot(candidate);
                operation.resourceScene->prepareTextFonts();
                std::function<void(const std::shared_ptr<bg2e::scene::Node>&)> collect;
                collect = [&](const auto& node)
                {
                    for (const auto& component : node->orderedComponents())
                    {
                        operation.resources.push_back({component, node->name()});
                    }
                    for (const auto& child : node->children())
                    {
                        collect(child);
                    }
                };
                collect(candidate);
            }
            if (operation.nextResource < operation.resources.size())
            {
                const auto& resource = operation.resources[operation.nextResource];
                _sceneLoader.setMessage("Loading " + resource.nodeName + "...");
                auto* renderable = dynamic_cast<bg2e::scene::DrawableRenderComponent*>(resource.component.get());
                const auto* ownerReference = dynamic_cast<bg2e::scene::DrawableComponent*>(resource.component.get());
                const auto priorPath = ownerReference ? ownerReference->resourcePath() : std::filesystem::path{};
                try
                {
                    resource.component->loadResources(*_engine);
                    if (ownerReference && !priorPath.empty() && ownerReference->resourcePath() != priorPath)
                    {
                        operation.resourceWarnings.push_back(resource.nodeName +
                            ": duplicate model source was separated into an independent owner destination: " +
                            ownerReference->resourcePath().string());
                    }
                    if (const auto* owner = dynamic_cast<bg2e::scene::DrawableComponent*>(resource.component.get());
                        owner && owner->hasPendingExport())
                    {
                        operation.resourceWarnings.push_back(resource.nodeName +
                            ": independent model copy could not be completely published; the in-memory resource is retained. Save the complete scene before closing.");
                    }
                    if (renderable && renderable->isSceneGeometry() && !renderable->resourcesLoaded())
                    {
                        operation.resourceWarnings.push_back(resource.nodeName +
                            ": model or material resources are unavailable; references and authored properties were retained.");
                    }
                }
                catch (const std::exception& error)
                {
                    if (!renderable || !renderable->isSceneGeometry())
                    {
                        throw;
                    }
                    operation.resourceWarnings.push_back(resource.nodeName + ": " + error.what() +
                        "; model reference retained. Other scene resources continue loading.");
                }
                ++operation.nextResource;
                _sceneLoader.setProgress(static_cast<float>(operation.nextResource) / operation.resources.size());
                _pendingIo = std::move(operation);
                requestSceneFrame();
                bg2e::app::MainLoop::current()->requestFrame();
                return; // Present the Loader between individual component uploads.
            }
        }
        else
        {
            candidate = operation.kind == Kind::New ? _stage->newDocumentRoot() : _stage->load(operation.path);
        }
        if (operation.resourceScene)
        {
            operation.resourceScene->releaseSceneRoot();
            operation.resourceScene.reset();
        }
        if (operation.resourceCleanupPlan && document()->root)
        {
            for (const auto& cache : operation.resourceCleanupContexts)
            {
                candidate->retainDrawableCacheContext(cache);
            }
        }
        if (operation.resourceCleanupPlan && !operation.resourceWarnings.empty())
        {
            throw std::runtime_error("Cleanup reload has unresolved drawable resources; no files were deleted. " +
                operation.resourceWarnings.front());
        }
        _stage->prepareTools(candidate);
        // Prepare all command ownership/callback storage before publication.
        auto commands = makeCommandDispatcher(document()->generation + 1);
        auto previousCommands = document()->commands;
        // Snapshot selected identities before tentative publication. The old
        // document remains owned by StageScene until reattachment succeeds.
        std::vector<bg2e::manipulation::SelectionItem> previousSelection;
        for (const auto& item : _selection->selectedItems())
        {
            previousSelection.push_back(*item);
        }
        if (auto deferred = dynamic_cast<bg2e::draw::RendererDeferred*>(renderer());
            deferred && deferred->environmentGenerator())
        {
            deferred->environmentGenerator()->resetSourceCache();
        }
        _stage->adopt(candidate, operation.kind == Kind::New ? std::filesystem::path{} : operation.path,
            std::move(commands), [&](bool restoring)
            {
                _selection->deselect();
                if (restoring)
                {
                    for (const auto& item : previousSelection)
                    {
                        if (auto node = item.node.lock(); node && _stage->contains(node.get()))
                        {
                            if (!item.expired() && node->drawableRender())
                            {
                                _selection->addToSelectedItems(node.get(), node->drawableRender(), item.submesh);
                            }
                            else
                            {
                                _selection->addNodeToSelection(node.get());
                            }
                        }
                    }
                }
                setScene(scene());
                // Commit extraction now, so a failed attach restores the old
                // graph AND renderer before the old history can be retired.
                DefaultRenderLoopDelegate::prepareFrame();
            });
        published = true;
        // Failed-recovery interactions can only be discarded with their old
        // document. Publication has succeeded, so release its paused writers.
        for (const auto& resume : _resumeTransformWriters)
        {
            resume();
        }
        _resumeTransformWriters.clear();
        _transformTransaction = 0;
        if (previousCommands)
        {
            previousCommands->shutdown();
            previousCommands.reset();
        }
        invalidateImports();
        for (int button = 0; button < 3; ++button)
        {
            _input.mouseButtonUp(scene().get(), button, 0, 0);
        }
        _clipboard.reset();
        _viewpointStatus.clear();
        // Publication succeeded and submitted work was drained at the boundary.
        // Old document jobs must not retain its cache or apply into this scene.
        stopLightmapBake(true);
        _bakeApplyQueued = false;
        // The new document owns its EnvironmentComponent, but environment
        // generation runs at Renderer::prepareFrame's stopped boundary.
        requestSceneFrame();
        _lastEnvironmentError.clear(); // A failed HDR on this document must be reported again.
        _status = operation.kind == Kind::New ? "New scene" : "Opened " + operation.path.filename().string();
        finishSceneResourceLoad();
        if (!operation.resourceWarnings.empty())
        {
            std::string warnings;
            for (const auto& warning : operation.resourceWarnings)
            {
                warnings += warning + "\n";
            }
            _status = "Scene opened with resource warnings; unresolved references were retained";
            bg2e::app::MessageBox::showWarning("Scene resource warnings", warnings,
                {{0, "OK", bg2e::app::MessageBox::Return}});
        }
        if (operation.resourceCleanupPlan)
        {
            _resourceAnalysis.reset();
            auto contexts = operation.resourceCleanupContexts;
            auto protection = resourceProtection(*document()->root, {}, contexts);
            carryProtection(operation.resourceCleanupPlan->analysis().protection, protection);
            const auto rebound = bg2e::db::SceneResourceManager::rebindCleanupPlan(*operation.resourceCleanupPlan, protection);
            const auto result = bg2e::db::SceneResourceManager::executeCleanup(rebound, protection);
            _status = "Deleted " + std::to_string(result.deleted.size()) + " unused scene files";
            if (!result.errors.empty())
            {
                std::string errors;
                for (const auto& error : result.errors)
                {
                    errors += error + "\n";
                }
                bg2e::app::MessageBox::showWarning("Scene cleanup incomplete", errors,
                    {{0, "OK", bg2e::app::MessageBox::Return}});
            }
        }
    }
    catch (const std::exception& error)
    {
        if (operation.kind == PendingIo::Kind::Save && !operation.saveVolume && !saveAttempted)
        {
            _stage->save(operation.path, operation.destinationConfirmed, true);
            _status = std::string("Recovery save attempted after: ") + error.what();
            return;
        }
        if (operation.resourceCleanupPlan || operation.kind == PendingIo::Kind::CleanupResources ||
            operation.kind == PendingIo::Kind::AnalyzeResources)
        {
            _resourceAnalysis.reset();
        }
        if (!commandFaulted())
        {
            _stage->discardCandidate(candidate);
        }
        finishSceneResourceLoad();
        _status = std::string(published ? "Scene opened; follow-up update failed: " : "Scene operation failed: ") + error.what();
        bg2e::app::MessageBox::showWarning("Scene operation failed", _status,
            {{0, "OK", bg2e::app::MessageBox::Return}});
        requestSceneFrame();
    }
    catch (...)
    {
        if (operation.kind == PendingIo::Kind::Save && !operation.saveVolume && !saveAttempted)
        {
            _stage->save(operation.path, operation.destinationConfirmed, true);
        }
        else
        {
            bg2e::app::MessageBox::showError("Scene operation failed",
                "An unknown error occurred. The current document remains open.");
        }
        _status = "Scene operation failed; document retained";
    }
}

}
