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
#include <bg2e/plugin/PluginManager.hpp>

#include <SDL2/SDL.h>
#include <utility>

namespace bg2e_composer {

namespace {

using Operation = bg2e::db::detail::PrefabOperation;
using Loop = bg2e::app::MainLoop;

struct PrefabSession {
    SceneImporter& importer;
    std::shared_ptr<SceneImporter::Job> job;
    std::shared_ptr<bg2e::scene::Node> source;
    bool escapeDown = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_ESCAPE] != 0;
    bool running = false;
    bool delivered = false;

    PrefabSession(SceneImporter& queue, std::shared_ptr<SceneImporter::Job> request,
        std::shared_ptr<bg2e::scene::Node> root)
        : importer(queue), job(std::move(request)), source(std::move(root))
    {
    }

    ~PrefabSession()
    {
        // MainLoop releases both closures before releasing its plugin lease.
        if (!delivered && job->prefab)
        {
            job->prefab->cancel();
            if (running)
            {
                importer.joinPrefab();
            }
            job->prefab.reset();
            job->registryLease.reset();
        }
    }
};

}

void AppDelegate::importPortablePrefab()
{
    if (!document() || sceneLoading() || _pendingIo || _simulation || volumeSessionActive())
    {
        _status = "Open an editable scene before importing a prefab";
        return;
    }
    const auto generation = document()->generation;
    try
    {
        const auto folder = bg2e::app::FileDialog::getPickFolderPath();
        if (folder.empty())
        {
            return;
        }
        std::string error;
        const auto file = bg2e::db::resolvePrefabLoadPath(folder, error);
        if (file.empty())
        {
            _status = _importStatus = error;
            bg2e::app::MessageBox::showError("Import Portable Prefab", error);
            return;
        }
        ImportRequest request;
        request.documentGeneration = generation;
        request.filePath = file;
        request.fileName = file.filename().string();
        request.portablePrefab = true;
        enqueueImport(std::move(request));
    }
    catch (const std::exception& error)
    {
        _status = _importStatus = error.what();
    }
}

void AppDelegate::exportPortablePrefab()
{
    if (!workspaceTransitionIdle() || _workspaceTransition || _simulation || volumeSessionActive() ||
        lightmapBakeActive() || _imports.active())
    {
        _status = "Finish the current operation before exporting a prefab";
        return;
    }
    const auto selected = selectedSceneBranches();
    auto source = selected.size() == 1 ? selected.front().lock() : nullptr;
    if (!source || !_stage->contains(source.get()))
    {
        _status = "Select exactly one scene node to export as a prefab";
        return;
    }
    const auto generation = document()->generation;
    try
    {
        const auto path = bg2e::app::FileDialog::getSaveFilePath({{"Portable prefab", "bg2prefab"}});
        if (path.empty())
        {
            return;
        }
        // Keep the native spelling until the package worker has inspected the
        // final directory. The dialog may have checked a different file.
        if (_pendingIo || sceneLoading() || !document() || generation != document()->generation)
        {
            _status = "Prefab export cancelled because the document changed";
            return;
        }
        PendingIo operation;
        operation.kind = PendingIo::Kind::ExportPrefab;
        operation.generation = generation;
        operation.targets = selected;
        operation.path = path;
        _pendingIo = std::move(operation);
        requestSceneFrame();
    }
    catch (const std::exception& error)
    {
        _status = error.what();
    }
}

void AppDelegate::cancelPrefabOperation()
{
    if (auto job = _prefabJob.lock())
    {
        job->cancelled = true;
        if (job->prefab)
        {
            job->prefab->cancel();
        }
    }
}

bool AppDelegate::currentPrefabJob(const SceneImporter::Job& job, bg2e::scene::Node* source)
{
    if (job.cancelled || !document() || !document()->commands || !_stage ||
        job.documentGeneration != document()->generation || job.rendererIdentity != renderer() ||
        job.rendererGeneration != rendererGeneration() ||
        job.sourceState != document()->commands->history().documentState())
    {
        return false;
    }
    if (source)
    {
        return _prefabJob.lock().get() == &job && _stage->contains(source);
    }
    auto parent = job.parent.lock();
    auto latest = _latestImportTokens.find(job.key);
    return parent && _stage->contains(parent.get()) &&
        latest != _latestImportTokens.end() && latest->second == job.token;
}

void AppDelegate::exportLibraryPrefab(std::shared_ptr<bg2e::scene::Node> source,
    std::shared_ptr<bg2e::db::detail::LibraryPrefabTarget> target,
    std::function<void(const bg2e::db::LibraryEditResult&, const std::string&)> completion)
{
    if (!source || !target || !target->session || !workspaceTransitionIdle() || _imports.active() ||
        _workspaceTransition || lightmapBakeActive() || _simulation || volumeSessionActive() ||
        !_stage || !_stage->contains(source.get()))
    {
        completion({}, "Library prefab export requires an idle document and a selected branch");
        return;
    }
    auto job = std::make_shared<SceneImporter::Job>();
    job->token = _nextImportToken++;
    job->libraryTarget = std::move(target);
    job->libraryCompletion = std::move(completion);
    job->documentGeneration = document()->generation;
    job->sourceState = document()->commands->history().documentState();
    job->rendererGeneration = rendererGeneration();
    job->rendererIdentity = renderer();
    startPrefabOperation(job, std::move(source));
}

void AppDelegate::startPrefabExport(std::shared_ptr<bg2e::scene::Node> source, std::filesystem::path destination)
{
    if (!source || destination.empty() || !document() || !document()->commands ||
        !workspaceTransitionIdle() ||
        _imports.active() || _workspaceTransition || lightmapBakeActive() || _simulation ||
        volumeSessionActive() || !_stage || !_stage->contains(source.get()))
    {
        _status = "Prefab export requires an idle document and a valid subtree";
        return;
    }
    auto job = std::make_shared<SceneImporter::Job>();
    job->token = _nextImportToken++;
    job->request.filePath = std::move(destination);
    job->documentGeneration = document()->generation;
    job->sourceState = document()->commands->history().documentState();
    job->rendererGeneration = rendererGeneration();
    job->rendererIdentity = renderer();
    startPrefabOperation(job, std::move(source));
}

void AppDelegate::startPrefabOperation(std::shared_ptr<SceneImporter::Job> job,
    std::shared_ptr<bg2e::scene::Node> source)
{
    const bool saving = bool(source);
    auto finish = [this, job, saving](std::string message)
    {
        _prefabJob.reset();
        _exportInProgress = false;
        if (saving)
        {
            _status = std::move(message);
            if (job->libraryCompletion)
            {
                job->libraryCompletion(job->libraryTarget->result, _status);
            }
        }
        else
        {
            job->error = std::move(message);
            job->done.store(true, std::memory_order_release);
        }
        requestSceneFrame();
        if (std::exchange(_closeAfterExport, false) && _quit)
        {
            _quit();
        }
    };
    _prefabJob = job;
    if (!Loop::current() || !_engine || !currentPrefabJob(*job, source.get()))
    {
        finish("Prefab request is no longer valid");
        return;
    }
    try
    {
        const auto initial = saving ? "Inspect prefab destination" : "Read prefab JSON";
        job->loader.setMessage(initial);
        auto notify = [loader = &job->loader](const std::string& label, int processed, int total)
        {
            loader->setMessage(label);
            loader->setProgress(total ? float(processed) / total : 0);
        };
        auto session = std::make_shared<PrefabSession>(_imports, job, source);
        if (!saving)
        {
            job->registryLease = bg2e::plugin::PluginManager::get().registryReadLease();
        }
        if (job->libraryTarget)
        {
            job->prefab = std::make_shared<Operation>(*source, *_engine, *job->libraryTarget, notify);
        }
        else if (saving)
        {
            job->prefab = std::make_shared<Operation>(*source, *_engine, job->request.filePath, notify);
        }
        else
        {
            job->prefab = std::make_shared<Operation>(job->request.filePath, _engine,
                document()->root->drawableCacheContext(), notify);
        }
        _exportInProgress = true;
        Loop::current()->runExclusiveOperation(initial, [this, session](bg2e::ui::Loader& loader)
        {
            auto& request = *session->job;
            auto& io = *request.prefab;
            const bool escape = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_ESCAPE] != 0;
            if (escape && !session->escapeDown)
            {
                cancelPrefabOperation();
            }
            session->escapeDown = escape;
            if (!currentPrefabJob(request, session->source.get()))
            {
                request.cancelled = true;
                io.cancel();
            }
            if (session->running && request.workerDone.load(std::memory_order_acquire))
            {
                _imports.joinPrefab();
                session->running = false;
                if (!request.cancelled && session->source)
                {
                    const auto directory = io.replacementDirectory();
                    if (!directory.empty())
                    {
                        using Box = bg2e::app::MessageBox;
                        if (Box::showWarning("Replace prefab folder",
                            "Replace this entire prefab folder, including its resources?\n\n" + directory.string() +
                            "\n\nFiles in this folder that the new prefab does not use will be deleted.",
                            {{0, "Cancel", Box::Esc}, {1, "Replace folder"}}) != 1)
                        {
                            cancelPrefabOperation();
                        }
                    }
                }
            }
            else if (!session->running)
            {
                switch (io.next())
                {
                case Operation::Step::Worker:
                    _imports.dispatchPrefab(session->job);
                    session->running = true;
                    break;
                case Operation::Step::Owner:
                    io.advance();
                    break;
                default:
                    return Loop::OperationStep::Complete;
                }
            }
            loader.setMessage(request.cancelled ? "Cancelling prefab operation..." :
                "Esc to cancel  |  " + request.loader.getMessage());
            loader.setProgress(request.loader.getProgress());
            return Loop::OperationStep::Present;
        }, [session, finish](std::exception_ptr error)
        {
            auto& request = *session->job;
            if (error)
            {
                finish("Could not run prefab operation");
                return;
            }
            auto& io = *request.prefab;
            if (io.next() == Operation::Step::Complete)
            {
                finish(io.report().warnings.empty() ? "Prefab saved" :
                    "Prefab saved with warnings: " + io.report().warnings.front());
            }
            else if (request.cancelled || io.next() == Operation::Step::Cancelled)
            {
                finish("Prefab operation cancelled");
            }
            else if (io.next() == Operation::Step::Ready)
            {
                session->delivered = true;
                finish({});
            }
            else
            {
                finish(io.report().error);
            }
        });
    }
    catch (const std::exception& error)
    {
        finish(error.what());
    }
}

}
