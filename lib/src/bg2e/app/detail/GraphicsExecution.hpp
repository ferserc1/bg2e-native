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

#pragma once

#include <bg2e/common.hpp>
#include <bg2e/gpu/Backend.hpp>
#include <bg2e/draw/EngineConfig.hpp>

#include <bg2e/math/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>

struct SDL_Window;

namespace bg2e {

namespace draw {
class Engine;
}

namespace ui {
class UserInterface;
}

namespace app {

class Application;

namespace detail {

// Internal extraction interface. Owns the selected engine and rendering
// coordinator on behalf of MainLoop. Not part of the application API.
class GraphicsExecution {
  public:
    virtual ~GraphicsExecution() = default;

    virtual gpu::WindowType windowType() const = 0;
    virtual bool userInterfaceReady() const
    {
        return true;
    }

    // Inspects the configured delegates without allocating SDL/GPU resources.
    virtual void validate(const Application& application) const = 0;

    // Invoked after successful validation, before the SDL window is created.
    // Reports whether the selected runtime path is available.
    virtual void ensureRuntimeAvailable() const = 0;

    // Called after the runtime boundary and before SDL/window allocation.
    virtual void prepare(const std::string&)
    {
    }

    virtual void initialize(
        SDL_Window* window,
        Application& application,
        ui::UserInterface& userInterface) = 0;

    virtual void initializeScene() = 0;

    // Records a resize request. The surface is not recreated during SDL
    // event dispatch.
    virtual void requestResize() = 0;

    // MainLoop passes milliseconds; the draw coordinator converts to seconds.
    virtual uint64_t renderedSceneCount() const = 0;
    virtual void frame(float deltaMilliseconds, bool renderingAllowed) = 0;

    virtual void waitIdle() = 0;

    virtual void setSceneMaxFrameRate(double)
    {
    }

    // Request another scene frame independently of presentation.
    virtual void requestSceneFrame()
    {
    }
    virtual bool isScenePaused() const = 0;
    virtual void pauseScene(const glm::vec4& clearColor) = 0;
    virtual void resumeScene() = 0;

    virtual draw::Engine* graphicsEngine() noexcept = 0;
    virtual void cleanupClients() = 0;
    virtual void cleanup() = 0;
};

std::unique_ptr<GraphicsExecution> createDrawGraphicsExecution(const draw::EngineConfig& config);

}
}
}
