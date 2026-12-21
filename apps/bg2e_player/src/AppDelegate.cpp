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

struct SceneLoad {
    std::filesystem::path folder;
    std::filesystem::path documentPath;
    bool startup = true;
    std::future<std::shared_ptr<bg2e::json::JsonNode>> document;
    std::shared_ptr<bg2e::scene::Scene> scene;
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

    bool advance(bg2e::ui::Loader& loader, bg2e::draw::Engine& engine)
    {
        using namespace std::chrono_literals;
        if (!scene && !document.valid())
        {
            const auto file = bg2e::db::resolveSceneLoadPath(folder);
            documentPath = file;
            folder = file.parent_path();
            loader.setMessage("Reading " + file.filename().string());
            document = std::async(std::launch::async, [file]
            {
                return bg2e::db::readSceneDocument(file);
            });
            return false;
        }
        if (document.valid())
        {
            if (document.wait_for(0ms) != std::future_status::ready)
            {
                return false;
            }
            scene = bg2e::scene::Scene::deserialize(document.get(), folder,
                bg2e::db::LibraryResolver::forDocument(documentPath));
            if (!scene->configuredMainCamera()->projection())
            {
                throw std::runtime_error("The scene camera requires a projection.");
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
    bg2e::app::MainLoop::current()->runExclusiveOperation("Opening scene...",
        [this, load = std::make_shared<SceneLoad>()](bg2e::ui::Loader& loader)
        {
            if (_playback->isRunning())
            {
                return Step::Complete;
            }
            if (std::exchange(load->startup, false))
            {
                try
                {
                    load->folder = bg2e::scene::Scene::defaultSimulationScenePath();
                }
                catch (const std::exception& error)
                {
                    bg2e::app::MessageBox::showError("Cannot open scene", error.what());
                }
            }
            if (load->folder.empty())
            {
                load->folder = bg2e::app::FileDialog().pickFolder();
                if (load->folder.empty())
                {
                    throw SceneSelectionCancelled{};
                }
            }
            try
            {
                if (!load->advance(loader, *_engine))
                {
                    return Step::Present;
                }
            }
            catch (const std::exception& error)
            {
                bg2e::app::MessageBox::showError("Cannot open scene", error.what());
                load->resources.clear();
                load->scene.reset();
                load->next = 0;
                load->folder.clear();
                loader.setMessage("Select a scene folder...");
                loader.setProgress(0.0f);
                return Step::Present;
            }

            _playback->start(load->scene);
            setScene(load->scene->rootNode()->shared_from_this());
            loader.setMessage("Preparing graphics...");
            return Step::Present;
        },
        [](std::exception_ptr error)
        {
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
