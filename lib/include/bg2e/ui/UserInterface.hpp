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
#include <bg2e/ui/UserInterfaceDelegate.hpp>
#include <SDL2/SDL.h>

#include <functional>
#include <bg2e/ui/TexturePreview.hpp>
#include <bg2e/ui/IconManager.hpp>
#include <bg2e/ui/ToolbarConfiguration.hpp>
#include <bg2e/ui/Skins.hpp>

namespace bg2e {
namespace draw {
class Engine;
class Texture;
}
namespace gpu {
class CommandBuffer;
class SurfaceFrame;
}

namespace ui {

class BG2E_API UserInterface {
  public:
    UserInterface();
    ~UserInterface();
    UserInterface(const UserInterface&) = delete;
    UserInterface& operator=(const UserInterface&) = delete;

    void init(draw::Engine*);
    bool initialized() const;
    static bool textInputActive();
    static void releaseInputFocus();
    static bool lastItemHovered();
    static bool wantsMouse();

    void processEvent(SDL_Event* event);

    void newFrame(gpu::CommandBuffer&, gpu::SurfaceFrame&);

    void draw(gpu::CommandBuffer&, gpu::SurfaceFrame&);

    void cleanup();

    // Available during delegate initialization; bound to this UI session.
    IconManager& icons();

    // Draw sessions only. Preview snapshots survive texture reload and become
    // invalid on cleanup. Create/draw on the UI thread; no producer mutation.
    std::shared_ptr<TexturePreview> texturePreview(const std::shared_ptr<draw::Texture>& texture);

    void setFrameOverride(std::function<void()> fn);
    void clearFrameOverride();

    inline void setDelegate(std::shared_ptr<UserInterfaceDelegate> delegate)
    {
        _delegate = delegate;
    }

    static float getScale()
    {
        return s_uiScale;
    }
    static void setScale(float scale);
    static void restoreAppearanceDefaults();

    // Queue an engine skin for the next frame. Call on the UI thread.
    // Can also be called before init(). This does not write preferences.
    void setSkin(const skins::Dark& skin);
    void setSkin(const skins::Light& skin);

    // Defaults belong to the active UI session. Before a session, get returns
    // IconsAndText/16; set requires an active session, including delegate initialization.
    // Changes are persisted to ui preferences. Per-toolbar overrides are separate.
    static ToolbarConfiguration getToolbarConfiguration();
    static void setToolbarConfiguration(const ToolbarConfiguration& configuration);

  protected:
    struct Impl;
    std::shared_ptr<Impl> _impl;

    std::shared_ptr<UserInterfaceDelegate> _delegate;

    std::function<void()> _frameOverride;

    void finishFrame();

    static float s_uiScale;
    static bool s_uiFontLoaded;
    static bool s_uiScaleChanged;

    static void updateScale();

  private:
    static void applyFrameStyle(const Impl* session);
};

}
}
