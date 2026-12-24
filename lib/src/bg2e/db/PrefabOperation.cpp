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

#include <bg2e/db/detail/PrefabOperation.hpp>

#include "ImportStage.hpp"
#include "LibraryStorage.hpp"
#include "../lib/SharedEditStrategy.hpp"
#include "../lib/StandaloneEditStrategy.hpp"
#include "PrefabImport.hpp"
#include "PrefabPackage.hpp"

#include <algorithm>
#include <atomic>

namespace bg2e::db::detail {

bool isBoundPrefabRoot(const scene::Node& node) noexcept
{
    const auto* root = dynamic_cast<const PrefabRoot*>(&node);
    return root && !root->pending && !root->bindingInProgress;
}

struct PrefabOperation::Impl {
    enum class Phase { Read, Restore, Bind, Begin, Capture, Images, Stage, Publish, Cleanup };

    std::filesystem::path path;
    draw::Engine* engine = nullptr;
    std::shared_ptr<draw::DrawableCache> cache;
    scene::SceneProgressCallback notify;
    scene::Node* source = nullptr;
    Phase phase = Phase::Read;
    Step step = Step::Worker;
    Step outcome = Step::Failed;
    std::atomic<bool> stop{false};
    int processed = 0;
    int packaging = 0;
    SceneSaveReport report;
    PreparedPrefab input;
    std::shared_ptr<PrefabRoot> root;
    PrefabSnapshot snapshot;
    LibraryPrefabTarget* library = nullptr;
    std::shared_ptr<const LibrarySnapshot> catalog;
    std::filesystem::path directory;
    std::unique_ptr<ImportStage> stage;
    std::unique_ptr<PrefabPackage> package;
    scene::SceneLoadProgress nodes{};
    std::optional<PrefabSteps> batches;

    void emit(const std::string& label, int value) noexcept
    {
        processed = std::max(processed, value);
        if (notify)
        {
            try
            {
                notify(label, processed, 10000);
            }
            catch (...)
            {
                notify = {};
            }
        }
    }

    scene::SceneProgressCallback range(int start, int end)
    {
        return [this, start, end](const std::string& label, int done, int total)
        {
            emit(label, start + (total > 0 ? int(double(end - start) * std::clamp(done, 0, total) / total) : 0));
        };
    }

    void end(Step result)
    {
        if (result == Step::Failed && report.error.empty())
        {
            report.error = "Prefab operation failed";
        }
        if (result == Step::Cancelled)
        {
            report.error.clear();
        }
        // Release suspended capture leases and provisional registrations here,
        // before any worker can remove the workspace borrowed by those frames.
        if (step == Step::Owner)
        {
            batches.reset();
        }
        outcome = result;
        phase = Phase::Cleanup;
        step = package ? Step::Worker : result;
    }

    // The catalog sees the package only after the complete folder exists.
    // ImportStage rolls it back if appending or persisting the node fails.
    bool publishLibrary()
    {
        auto& session = *library->session;
        if (session.snapshot() != catalog)
        {
            report.error = "The library changed during prefab export";
            return false;
        }
        auto& list = session.children(library->parent);
        const auto folder = package->base().filename();
        const auto file = directory / folder / (folder.string() + ".bg2prefab");
        const auto name = source->name().empty() ? "Prefab" : source->name();
        stage->publish({folder});
        std::vector<std::unique_ptr<lib::Node>> nodes;
        if (catalog)
        {
            lib::detail::SharedEditStrategy strategy(session.library(), directory);
            nodes.push_back(strategy.makeModel(list, name, file, false));
        }
        else
        {
            nodes.push_back(lib::detail::StandaloneEditStrategy::makeModel(name, file));
        }
        library->result = session.append(list, std::move(nodes));
        stage->keepPublished();
        return true;
    }

    bool run()
    {
        auto cancelled = [this]()
        {
            return stop.load();
        };
        switch (phase)
        {
        case Phase::Read:
            emit("Read prefab JSON", 0);
            if (!preparePrefab(path, input, report.error, [this](size_t, std::string_view label, size_t i, size_t)
                {
                    if (label == "file")
                    {
                        emit("Check prefab dependency " + std::to_string(i + 1), processed);
                    }
                    if (label == "nodes" && i == 0)
                    {
                        emit("Validate prefab nodes", processed);
                    }
                    return !stop.load();
                }, range(500, 4800), &report.warnings))
            {
                return false;
            }
            nodes = {range(5000, 6900), 0, static_cast<int>(input.nodeCount)};
            phase = Phase::Restore;
            step = Step::Owner;
            emit("Restore prefab nodes", 5000);
            return true;
        case Phase::Restore:
            if (!batches)
            {
                root = std::make_shared<PrefabRoot>();
                batches.emplace(root->restore(input, report.error, &nodes, &report.warnings));
            }
            break;
        case Phase::Bind:
            if (!batches)
            {
                batches.emplace(root->bind(*engine, cache, report.error, &nodes, cancelled, true, &report.warnings));
            }
            break;
        case Phase::Begin:
            package = std::make_unique<PrefabPackage>(report, [this](const std::string& label, int i, int)
            {
                constexpr int starts[] = {0, 3000, 4000, 8000, 9400};
                if (i >= 0 && i < 5)
                {
                    packaging = i;
                    emit(label, starts[i]);
                }
            }, cancelled);
            if (library)
            {
                stage = std::make_unique<ImportStage>(directory);
                path = stage->path() / ("prefab-" + utils::uniqueId());
            }
            if (!package->begin(path))
            {
                return false;
            }
            phase = Phase::Capture;
            step = Step::Owner;
            emit("Capture prefab tree", 500);
            return true;
        case Phase::Capture:
            if (!batches)
            {
                batches.emplace(captureBatches(*source, *engine, package->base(), snapshot, report, range(500, 2900)));
            }
            break;
        case Phase::Images:
            if (!batches)
            {
                batches.emplace(package->imageBatches(snapshot, range(3000, 3900)));
            }
            break;
        case Phase::Stage:
            if (!package->stage(snapshot, [this](const std::string& label, int done, int total)
                {
                    (packaging == 2 ? range(4000, 8000) : range(8000, 9300))(label, done, total);
                }) || !package->validateCommit())
            {
                return false;
            }
            emit("Publish prefab directory", 9900);
            phase = Phase::Publish;
            step = Step::Owner;
            return true;
        case Phase::Publish:
            if (!package->publishChecked() || (library && !publishLibrary()))
            {
                return false;
            }
            end(Step::Complete);
            return true;
        case Phase::Cleanup:
            package.reset();
            stage.reset();
            step = outcome;
            if (step == Step::Complete)
            {
                emit("Prefab saved", 10000);
            }
            return true;
        }

        if (batches->advance())
        {
            return true;
        }
        const bool ok = batches->success();
        batches.reset();
        if (!ok)
        {
            return false;
        }
        if (phase == Phase::Restore && engine)
        {
            nodes = {range(7000, 9900), 0, 0};
            phase = Phase::Bind;
            emit("Prepare prefab resources", 7000);
        }
        else if (phase == Phase::Capture)
        {
            phase = Phase::Images;
            emit("Prepare prefab images", 3000);
        }
        else if (phase == Phase::Images)
        {
            phase = Phase::Stage;
            step = Step::Worker;
            emit("Encode prefab geometry", 4000);
        }
        else
        {
            step = Step::Ready;
            emit("Adopt prefab", 9999);
        }
        return true;
    }
};

PrefabOperation::PrefabOperation(std::filesystem::path path, draw::Engine* engine,
    std::shared_ptr<draw::DrawableCache> cache, scene::SceneProgressCallback notify)
    : _impl(std::make_unique<Impl>())
{
    _impl->path = std::move(path);
    _impl->engine = engine;
    _impl->cache = std::move(cache);
    _impl->notify = std::move(notify);
}

PrefabOperation::PrefabOperation(scene::Node& source, draw::Engine& engine, std::filesystem::path path,
    scene::SceneProgressCallback notify)
    : PrefabOperation(std::move(path), &engine, {}, std::move(notify))
{
    _impl->source = &source;
    _impl->phase = Impl::Phase::Begin;
}

PrefabOperation::PrefabOperation(scene::Node& source, draw::Engine& engine, LibraryPrefabTarget& target,
    scene::SceneProgressCallback notify)
    : PrefabOperation(source, engine, std::filesystem::path{}, std::move(notify))
{
    if (!target.session)
    {
        _impl->report.error = "No active library for prefab export";
        _impl->step = Step::Failed;
        return;
    }
    target.result = {};
    _impl->library = &target;
    _impl->catalog = target.session->snapshot();
    _impl->directory = resourceDirectory(target.session->path());
}

PrefabOperation::~PrefabOperation() = default;

PrefabOperation::Step PrefabOperation::next() const noexcept
{
    return _impl->step == Step::Ready && _impl->stop ? Step::Cancelled : _impl->step;
}

const SceneSaveReport& PrefabOperation::report() const
{
    return _impl->report;
}

std::shared_ptr<scene::Node> PrefabOperation::candidate() const
{
    return (_impl->step == Step::Complete || (_impl->step == Step::Ready && !_impl->stop)) ? _impl->root : nullptr;
}

std::filesystem::path PrefabOperation::replacementDirectory() const
{
    if (_impl->phase == Impl::Phase::Capture && !_impl->batches && _impl->package &&
        _impl->package->needsFolderConfirmation())
    {
        return _impl->package->base();
    }
    return {};
}

void PrefabOperation::cancel() noexcept
{
    _impl->stop = true;
}

void PrefabOperation::accept() noexcept
{
    if (_impl->step == Step::Ready && !_impl->stop)
    {
        _impl->root->unadopted.clear();
        _impl->step = Step::Complete;
        _impl->emit("Prefab loaded", 10000);
    }
}

void PrefabOperation::advance() noexcept
{
    auto& op = *_impl;
    if (op.step != Step::Owner && op.step != Step::Worker)
    {
        return;
    }
    try
    {
        if (op.phase == Impl::Phase::Cleanup)
        {
            op.run();
            return;
        }
        if (!op.stop && op.run() && (!op.stop || op.phase == Impl::Phase::Cleanup))
        {
            return;
        }
    }
    catch (const std::exception& e)
    {
        op.report.error = e.what();
    }
    catch (...)
    {
    }
    op.end(op.stop ? Step::Cancelled : Step::Failed);
}

bool PrefabOperation::finish() noexcept
{
    while (next() == Step::Owner || next() == Step::Worker)
    {
        advance();
    }
    accept();
    return next() == Step::Complete;
}

}
