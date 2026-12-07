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

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "draw/editor_tools/probe.hpp"
#include "draw/renderer_initialization/probe.hpp"
#include "draw/renderer_lifecycle/probe.hpp"
#include "draw/update_synchronization/probe.hpp"

#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/gpu/Factory.hpp>

#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>

int main(int argc, char** argv)
{
    if (argc != 4)
    {
        std::cerr << "Usage: test_window_probes PROBE BACKEND SHADERS\n";
        return 2;
    }
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::cout << "BG2E_CTEST_SKIP: " << SDL_GetError() << '\n';
        return 0;
    }
    struct SdlSession {
        ~SdlSession() { SDL_Quit(); }
    } session;
    using namespace bg2e;
    try
    {
        draw::EngineConfig config;
        const bool metal = std::string_view(argv[2]) == "metal";
        config.backend = metal ? gpu::BackendType::Metal : gpu::BackendType::Vulkan;
        config.applicationName = "bg2e CTest window probe";
        const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
            SDL_CreateWindow("bg2e CTest", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                480, 320, metal ? SDL_WINDOW_METAL : SDL_WINDOW_VULKAN), SDL_DestroyWindow);
        if (!window)
        {
            throw std::runtime_error(SDL_GetError());
        }
        auto backend = gpu::Factory::acquireBackend(config.backend);
        draw::Engine engine;
        engine.init(window.get(), *backend, config);
        try
        {
            const std::string_view probe(argv[1]);
            if (probe == "draw_renderer_initialization")
            {
                draw::tests::runInitializationPreferencesProbe(engine);
            }
            else if (probe == "draw_renderer_lifecycle")
            {
                draw::tests::runRendererLifecycleProbe(engine);
            }
            else if (probe == "draw_editor_tools")
            {
                auto delegate = std::make_shared<model_edit::AppDelegate>();
                draw::RenderLoop loop;
                loop.setDelegate(delegate);
                loop.init(&engine);
                loop.initScene();
                loop.frame(1.0f / 60.0f);
                model_edit::tests::runEditorToolsProbe(delegate, engine);
                loop.cleanup();
            }
            else if (probe == "draw_update_synchronization")
            {
                draw::RendererConfiguration configuration;
                configuration.upscaler = std::make_shared<draw::ResamplingUpscaler>();
                auto delegate = std::make_shared<draw::DefaultRenderLoopDelegate>(
                    std::make_unique<draw::RendererDeferred>(std::filesystem::path(argv[3])), configuration);
                draw::RenderLoop loop;
                loop.setDelegate(delegate);
                loop.init(&engine);
                loop.initScene();
                loop.frame(1.0f / 60.0f);
                const bool passed = draw::tests::runUpdateSynchronizationProbe(*delegate);
                loop.cleanup();
                if (!passed)
                {
                    throw std::runtime_error("Renderer synchronization probe failed");
                }
            }
            else
            {
                throw std::invalid_argument("Unknown window probe");
            }
        }
        catch (...)
        {
            engine.cleanup();
            throw;
        }
        engine.cleanup();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
