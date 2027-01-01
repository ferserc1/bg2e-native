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
#include <bg2e/draw/EngineConfig.hpp>
#include <bg2e/gpu/Common.hpp>

#include <memory>

struct SDL_Window;

namespace bg2e {

namespace gpu {
class Backend;
class Instance;
class PhysicalDevice;
class Device;
class Surface;
class WindowSurface;
class OffscreenSurface;
class CleanupManager;
}

namespace ui::detail {
class TextureUserInterface;
}

namespace draw {

class DrawableCache;

// Experimental draw engine. Owns the GPU context and global lifecycle.
// The SDL window and shared Instance wrapper are borrowed. Factory backends
// are retained; caller-owned backends must outlive the Engine. Engine controls
// the initialized Instance lifetime and exclusively owns the remaining objects.
class BG2E_API Engine {
  public:
    Engine();
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    void init(SDL_Window* window, gpu::Backend& backend, const EngineConfig& config);
    // Windowless context; Undefined depth omits the surface's depth target.
    void init(gpu::Size2D extent, gpu::Backend& backend, const EngineConfig& config);
    void cleanup();

    gpu::BackendType backendType() const;
    gpu::Instance* instance() const;
    gpu::PhysicalDevice* physicalDevice() const;
    gpu::Device* device() const;
    // surface() preserves the window-only accessor; null in headless mode.
    gpu::WindowSurface* surface() const;
    gpu::Surface* renderSurface() const;
    gpu::OffscreenSurface* offscreenSurface() const;
    uint32_t frameSlotCount() const;
    gpu::CleanupManager& cleanupManager();
    DrawableCache& drawableCache();
    // Independent residency scope on this same device, tracked through shutdown.
    std::shared_ptr<DrawableCache> createDrawableCache();

  private:
    friend class ui::detail::TextureUserInterface;

    void initialize(SDL_Window* window, gpu::Size2D extent, gpu::Backend& backend,
        const EngineConfig& config, bool offscreen);

    struct Impl;
    std::unique_ptr<Impl> _impl;
};

}
}
