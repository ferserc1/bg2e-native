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
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/app/MessageBox.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/detail/ProjectSceneHost.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/base/Log.hpp>
#include <bg2e/gpu/CleanupManager.hpp>
#include <bg2e/gpu/Device.hpp>
#include <algorithm>
#include <bg2e/db/scene.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/db/scene_path.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/ui/Loader.hpp>

#include <chrono>
#include <filesystem>
#include <future>
#include <stdexcept>
#include <utility>
#include <vector>

namespace bg2e_player {
namespace {

using Step = bg2e::app::MainLoop::OperationStep;

using Result = bg2e::scene::SceneOpenResult;
using Scene = bg2e::scene::Scene;
using Host = bg2e::scene::detail::ProjectSceneHost;
namespace fs = std::filesystem;

void releaseTree(bg2e::scene::Node& node)
{
    if (auto* text = node.getComponent<bg2e::scene::TextComponent>())
    {
        text->releaseResources();
    }
    if (auto* instance = node.drawableInstance())
    {
        const auto result = instance->releaseResources();
        if (!result.ok())
        {
            bg2e_log_warning << result.message << bg2e_log_end;
        }
    }
    if (auto* owner = node.drawable())
    {
        if (auto drawable = owner->drawable(); drawable && !drawable->cacheUsage().registered)
        {
            drawable->cleanup();
        }
    }
    for (const auto& child : node.children())
    {
        releaseTree(*child);
    }
}

void retire(std::shared_ptr<bg2e::scene::Node> root, bg2e::draw::Engine& engine)
{
    bg2e::gpu::Device::ResourceUpdateScope scope(*engine.device());
    engine.device()->waitIdleForResourceUpdate();
    const auto cache = root->drawableCacheContext();
    releaseTree(*root);
    root.reset();
    engine.cleanupManager().flushDeferred();
    if (cache && cache->active())
    {
        const auto result = cache->clear();
        if (!result)
        {
            bg2e_log_warning << result.diagnostic.message << bg2e_log_end;
        }
    }
}

struct SceneLoad {
    fs::path documentPath;
    bool startup = true;
    bool finished = false;
    std::future<std::shared_ptr<bg2e::json::JsonNode>> document;
    std::shared_ptr<bg2e::json::JsonNode> schema;
    std::shared_ptr<Scene> scene;
    std::vector<std::shared_ptr<bg2e::scene::Component>> resources;
    size_t next = 0;

    void collect(const bg2e::scene::Node& node)
    {
        const auto& components = node.orderedComponents();
        resources.insert(resources.end(), components.begin(), components.end());
        for (const auto& child : node.children())
        {
            collect(*child);
        }
    }

    bool read(bg2e::ui::Loader& loader)
    {
        using namespace std::chrono_literals;
        if (!document.valid())
        {
            loader.setMessage("Reading " + documentPath.filename().string());
            document = std::async(std::launch::async, [file = documentPath]
            {
                return bg2e::db::readSceneDocument(file);
            });
            return false;
        }
        if (document.wait_for(0ms) != std::future_status::ready)
        {
            return false;
        }
        schema = document.get();
        return true;
    }

    bool advance(bg2e::ui::Loader& loader, bg2e::draw::Engine& engine, std::string& error)
    {
        using namespace std::chrono_literals;
        if (!scene)
        {
            scene = Scene::deserialize(std::move(schema), documentPath.parent_path(),
                bg2e::db::LibraryResolver::forDocument(documentPath));
            if (!scene->configuredMainCamera()->projection())
            {
                error = "The scene camera requires a projection.";
                return false;
            }
            auto* root = scene->rootNode();
            root->setDrawableCacheContext(engine.createDrawableCache());
            scene->prepareTextFonts();
            collect(*root);
            loader.setMessage("Loading scene resources...");
            return false;
        }

        if (next == resources.size())
        {
            return true;
        }

        // Keep GPU work on the owning thread. Batch cheap components together.
        const auto deadline = std::chrono::steady_clock::now() + 8ms;
        while (next < resources.size())
        {
            resources[next]->loadResources(engine);
            ++next;
            if (std::chrono::steady_clock::now() >= deadline)
            {
                break;
            }
        }
        if (next < resources.size())
        {
            loader.setMessage("Loading scene resources (" + std::to_string(next) + " / " +
                std::to_string(resources.size()) + ")");
            loader.setProgress(static_cast<float>(next) / static_cast<float>(resources.size()));
            return false;
        }
        loader.setProgress(1.0f);
        loader.setMessage("Starting simulation and renderer...");
        return false;
    }
};

}

AppDelegate::AppDelegate(std::shared_ptr<bg2e::physics::SimulationDelegate> simulation)
    : DefaultRenderLoopDelegate(std::make_unique<bg2e::draw::RendererDeferred>()),
      _playback(std::move(simulation))
{
    setContinuousRendering(true);
}

void AppDelegate::initScene()
{
    DefaultRenderLoopDelegate::initScene();
    beginLoad({});
}

Result AppDelegate::requestScene(const std::shared_ptr<Scene>& source, const std::string& name)
{
    if (_playback->scene() != source.get())
    {
        return Result::NotActive;
    }
    if (_transitionPending)
    {
        return Result::Busy;
    }
    const auto names = Scene::projectScenes();
    if (!std::ranges::binary_search(names, name))
    {
        return Result::SceneNotFound;
    }

    auto* loop = bg2e::app::MainLoop::current();
    _transitionPending = true;
    loop->safeUpdateScene([weak = weak_from_this(), origin = std::weak_ptr<Scene>(source), name]
    {
        const auto owner = weak.lock();
        if (!owner)
        {
            return;
        }
        const auto active = origin.lock();
        if (!active || active.get() != owner->_playback->scene())
        {
            owner->_transitionPending = false;
            return;
        }
        try
        {
            const auto directory = bg2e::app::MainLoop::current()->sdkScenePath();
            const fs::path stem(std::u8string(name.begin(), name.end()));
            auto file = directory / stem / stem;
            file += ".json";
            std::error_code ec;
            if (!directory.empty() && fs::is_directory(fs::symlink_status(file.parent_path(), ec)) &&
                fs::is_regular_file(fs::symlink_status(file, ec)))
            {
                owner->beginLoad(file);
                return;
            }
            bg2e_log_error << "Project scene is no longer available: " << name << bg2e_log_end;
        }
        catch (const std::exception& error)
        {
            bg2e_log_error << "Could not queue project scene: " << error.what() << bg2e_log_end;
        }
        owner->_transitionPending = false;
    });
    return Result::Accepted;
}

void AppDelegate::unloadScene()
{
    // A request from simulationStarted can precede the first visible frame.
    // Commit that scene first even if the application has been minimized.
    if (!renderer() || scene().get() != _playback->scene()->rootNode())
    {
        DefaultRenderLoopDelegate::prepareFrame();
    }
    auto previous = scene();
    _playback->stop();
    // Object bindings and temporal passes retain frame leases even after a
    // scene detach. Retire the graph before loading the next scene, preserving
    // the configured passes and the Player's output-relative sizing.
    if (renderer())
    {
        auto configuration = renderer()->configuration();
        configuration.internalExtent = {};
        setRenderer(std::make_unique<bg2e::draw::RendererDeferred>(), std::move(configuration));
    }
    setScene(nullptr);
    // The exclusive step is already between frames. Commit the queued detach
    // here, even when minimized, before dropping any GPU resource owners.
    DefaultRenderLoopDelegate::prepareFrame();
    retire(std::move(previous), *_engine);
}

void AppDelegate::beginLoad(const fs::path& target)
{
    auto load = std::make_shared<SceneLoad>();
    load->startup = target.empty();
    load->documentPath = target;
    bg2e::app::MainLoop::current()->runExclusiveOperation("Opening scene...",
        [this, load](bg2e::ui::Loader& loader)
        {
            if (load->finished)
            {
                return Step::Complete;
            }
            std::string error;
            try
            {
                if (std::exchange(load->startup, false))
                {
                    const auto folder = Scene::defaultSimulationScenePath();
                    if (!folder.empty())
                    {
                        load->documentPath = bg2e::db::resolveSceneLoadPath(folder);
                    }
                }
                if (load->documentPath.empty())
                {
                    const auto folder = bg2e::app::FileDialog().pickFolder();
                    if (folder.empty())
                    {
                        bg2e::app::MainLoop::current()->exit();
                        return Step::PollGpu;
                    }
                    load->documentPath = bg2e::db::resolveSceneLoadPath(folder);
                }
                if (!load->schema && !load->scene)
                {
                    if (!load->read(loader))
                    {
                        return Step::Present;
                    }
                    if (_playback->isRunning())
                    {
                        if (!bg2e::db::validateSceneForPlayback(load->schema, load->documentPath, error))
                        {
                            bg2e::app::MessageBox::showError("Cannot open scene", error);
                            return Step::Complete;
                        }
                        unloadScene();
                        loader.setMessage("Preparing scene...");
                        return Step::Present;
                    }
                }
                if (load->advance(loader, *_engine, error))
                {
                    Host::setDocument(*load->scene, load->documentPath);
                    Host::bind(*load->scene, [weak = weak_from_this(), source = std::weak_ptr<Scene>(load->scene)]
                        (const std::string& name)
                    {
                        const auto owner = weak.lock();
                        const auto active = source.lock();
                        return owner && active ? owner->requestScene(active, name) : Result::NotActive;
                    });
                    _playback->start(load->scene);
                    setScene(load->scene->rootNode()->shared_from_this());
                    _document = load->documentPath;
                    load->finished = true;
                    loader.setMessage("Preparing graphics...");
                    return Step::Present;
                }
                if (error.empty())
                {
                    return Step::Present;
                }
            }
            catch (const std::exception& failure)
            {
                error = failure.what();
            }

            bg2e::app::MessageBox::showError("Cannot open scene", error);
            if (_playback->isRunning())
            {
                // A failed read or preflight left the live simulation untouched.
                return Step::Complete;
            }
            const auto retry = load->documentPath != _document ? _document : fs::path{};
            _document.clear();
            load->resources.clear();
            if (load->scene)
            {
                auto root = load->scene->releaseSceneRoot();
                load->scene.reset();
                retire(std::move(root), *_engine);
            }
            *load = SceneLoad{};
            load->startup = false;
            load->documentPath = retry;
            loader.setProgress(0.0f);
            loader.setMessage(retry.empty() ? "Select a scene folder..." : "Reloading previous scene...");
            return Step::Present;
        },
        [this](std::exception_ptr error)
        {
            _transitionPending = false;
            if (error)
            {
                std::rethrow_exception(error);
            }
        });
}

void AppDelegate::prepareFrame()
{
    // Present the loader before initializing the deferred renderer. Bind the
    // renderer and its preferences only once the real scene is available.
    if (_playback->isRunning())
    {
        DefaultRenderLoopDelegate::prepareFrame();
    }
}

}
