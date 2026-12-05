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
#include "EvaluatedSceneSnapshot.hpp"

#include <bg2e/app/MainLoop.hpp>
#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
#include <utility>

namespace bg2e_composer {

void AppDelegate::exportEnvironmentCapture(std::shared_ptr<bg2e::scene::EnvironmentCaptureComponent> component,
    const std::filesystem::path& folder)
{
    const auto generation = document()->generation;
    enqueueRendererUpdate(rendererGeneration(), [this, generation, component, folder](auto&)
    {
        if (!workspaceTransitionIdle() || _workspaceTransition || lightmapBakeActive() ||
            document()->generation != generation || !component->ownerNode() ||
            !_stage->contains(component->ownerNode()) || component->directory() != folder)
        {
            _status = "Environment capture requires an idle document and a valid destination";
            return;
        }
        using Loop = bg2e::app::MainLoop;
        using Export = bg2e::scene::EnvironmentExport;
        struct Operation {
            explicit Operation(std::shared_ptr<bg2e::scene::Node> root) : snapshot(std::move(root))
            {
            }
            EvaluatedSceneSnapshot snapshot;
            std::unique_ptr<Export> job;
        };
        try
        {
            auto operation = std::make_shared<Operation>(document()->root);
            _exportInProgress = true;
            Loop::current()->runExclusiveOperation("Preparing environment capture...",
                [this, generation, operation, component, folder](bg2e::ui::Loader& loader)
                {
                    if (!operation->job)
                    {
                        if (!document() || document()->generation != generation || component->directory() != folder ||
                            !_stage->contains(component->ownerNode()))
                        {
                            throw std::runtime_error("Environment capture target changed");
                        }
                        auto& snapshot = operation->snapshot;
                        if (!snapshot.advance())
                        {
                            return Loop::OperationStep::Present;
                        }
                        if (!snapshot.warnings.empty())
                        {
                            throw std::runtime_error(snapshot.warnings);
                        }
                        auto copy = std::static_pointer_cast<bg2e::scene::EnvironmentCaptureComponent>(component->clone());
                        snapshot.nodes.at(component->ownerNode())->addComponent(copy);
                        copy->loadResources(*_engine);
                        operation->job = copy->beginExport();
                    }
                    else
                    {
                        const auto step = operation->job->advance();
                        if (step == Export::Step::WaitingForGpu)
                        {
                            return Loop::OperationStep::PollGpu;
                        }
                        if (step == Export::Step::Complete)
                        {
                            return Loop::OperationStep::Complete;
                        }
                    }
                    loader.setMessage(operation->job->message());
                    loader.setProgress(operation->job->progress());
                    return Loop::OperationStep::Present;
                }, [this, folder](std::exception_ptr error)
                {
                    _exportInProgress = false;
                    try
                    {
                        if (error)
                        {
                            std::rethrow_exception(error);
                        }
                        _status = "Environment capture exported to " + folder.string();
                    }
                    catch (const std::exception& failure)
                    {
                        _status = failure.what();
                    }
                    catch (...)
                    {
                        _status = "Environment capture failed";
                    }
                    requestSceneFrame();
                    if (std::exchange(_closeAfterExport, false) && _quit)
                    {
                        _quit();
                    }
                });
        }
        catch (const std::exception& error)
        {
            _exportInProgress = false;
            _status = error.what();
        }
    });
    requestSceneFrame();
}

}
