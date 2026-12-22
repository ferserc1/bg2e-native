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
#include <bg2e/app/Application.hpp>
#include <bg2e/app/InputManager.hpp>
#include <bg2e/app/Shortcuts.hpp>
#include <bg2e/draw/EngineConfig.hpp>
#include <bg2e/ui/UserInterface.hpp>
#include <bg2e/ui/Loader.hpp>
#include <bg2e/base/Timeout.hpp>

#include <filesystem>
#include <functional>
#include <cstdint>
#include <memory>
#include <atomic>
#include <vector>
#include <utility>
#include <thread>
#include <mutex>
#include <queue>
#include <exception>

#include <bg2e/math/glm.hpp>

namespace bg2e::db {
class LibraryEditSession;
class LibrarySnapshot;
}

namespace bg2e {
namespace app {

enum class ApplicationMode
{
    Standalone,
    SdkComposer,
    SdkPlayer,
    PackagedPlayer
};

namespace detail {
class GraphicsExecution;
}

struct WindowConfig {
    std::string title = "";

    // Initial position. Negative values → default system position.
    int32_t x = -1;
    int32_t y = -1;

    // Initial size when not maximised or in full screen mode.
    uint32_t width = 1280;
    uint32_t height = 720;

    // Window states
    bool isMaximized = false;
    bool isFullscreen = false;

    // Common options
    bool resizable = true;
    bool decorated = true; // With border and title bar
    bool alwaysOnTop = false;

    // Preferences
    bool persistentSize = false;

    // ------------------------------------------------
    // Factory methods
    // ------------------------------------------------

    static WindowConfig withSize(
        const std::string& title,
        uint32_t w,
        uint32_t h,
        bool persistentSize = false)
    {
        WindowConfig c;
        c.title = title;
        c.width = w;
        c.height = h;
        c.persistentSize = persistentSize;
        return c;
    }

    static WindowConfig withPositionAndSize(
        const std::string& title,
        int32_t x, int32_t y,
        uint32_t w, uint32_t h,
        bool persistentSize = false)
    {
        WindowConfig c;
        c.title = title;
        c.x = x;
        c.y = y;
        c.width = w;
        c.height = h;
        c.persistentSize = persistentSize;
        return c;
    }

    static WindowConfig maximized(const std::string& title, bool persistentSize = false)
    {
        WindowConfig c;
        c.title = title;
        c.isMaximized = true;
        c.persistentSize = persistentSize;
        return c;
    }

    static WindowConfig fullscreen(const std::string& title)
    {
        WindowConfig c;
        c.title = title;
        c.isFullscreen = true;
        return c;
    }
};

struct SafeUpdateToken {
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
    ~SafeUpdateToken()
    {
        *alive = false;
    }
};

class BG2E_API MainLoop {
    struct SafeUpdateSceneEntry {
        std::function<void()> function;
        std::weak_ptr<SafeUpdateToken> token;
        bool hasToken = false;
    };

  public:
    MainLoop(const std::string& appId);
    MainLoop(std::string&& appId);
    MainLoop(std::string appId, ApplicationMode mode);
    ~MainLoop();

    ApplicationMode mode() const { return _mode; }

    // Resolve the runtime scene directory independently of the selected startup roles.
    // Empty outside the SDK or without a usable deployment. Optionally report its config file.
    std::filesystem::path sdkScenePath(std::filesystem::path* configFile = nullptr) const;

    const std::filesystem::path& sdkLibraryPath() const { return _sdkLibraryPath; }

    // SDK readers retain a snapshot for a job and compare it again on the owning thread.
    std::shared_ptr<const db::LibrarySnapshot> librarySnapshot() const;

    // Owning thread only. Only the SDK Composer has an application edit session.
    std::shared_ptr<db::LibraryEditSession> libraryEditor() const { return _libraryEditor; }

    inline const std::string& appId() const
    {
        return _appId;
    }

    inline void initWindowConfig(const WindowConfig& config)
    {
        _windowConfig = config;
    }
    inline void initWindowConfig(WindowConfig&& config)
    {
        _windowConfig = std::move(config);
    }

    // Main-thread only. Logical window dimensions, independent of drawable
    // pixel density. Updated before initialization callbacks and on resize;
    // returns zero outside an active run.
    glm::uvec2 windowSize() const
    {
        return _windowSize;
    }

    static MainLoop* current()
    {
        return _mainLoopInstance;
    }

    static Shortcuts& shortcuts()
    {
        return MainLoop::current()->_shortcuts;
    }

    int32_t run(Application* application);

    // Override the default draw backend, formats and validation settings.
    int32_t run(Application* application, const draw::EngineConfig& config);

    void exit();

    inline void setOnExitFunction(std::function<bool()> fn)
    {
        _onExitFunction = fn;
    }

    bg2e::base::Timeout& timeout()
    {
        return _timeout;
    }

    // Main-thread only. The native title is refreshed by the active event loop.
    void setWindowTitle(std::string title);
    void setWindowTitleSuffix(std::string suffix);
    bool showSceneFpsInWindowTitle() const { return _showSceneFpsInWindowTitle; }
    void setShowSceneFpsInWindowTitle(bool enabled);
    void restoreWindowTitleDefaults();

    static constexpr double defaultForegroundSceneMaxFrameRate = 0.0;
    static constexpr double defaultBackgroundSceneMaxFrameRate = 0.5;
    static constexpr double defaultBackgroundMaxFrameRate = 1.0;
    static constexpr bool defaultBackgroundFrameRateLimitEnabled = false;
    void restoreFrameRateDefaults(bool sceneOnly);
    void setBackgroundFrameRateLimitEnabled(bool enabled);

    // Main-thread only. Draw scene-only limits, independent of UI presentation.
    // Zero is unlimited.
    void setSceneFrameRateLimits(double foregroundFps, double backgroundFps);
    double foregroundSceneMaxFrameRate() const
    {
        return _foregroundSceneMaxFrameRate;
    }
    double backgroundSceneMaxFrameRate() const
    {
        return _backgroundSceneMaxFrameRate;
    }

    inline bool backgroundFrameRateLimitEnabled() const
    {
        return _backgroundFrameRateLimitEnabled.load();
    }

    void setBackgroundMaxFrameRate(double fps);
    inline double backgroundMaxFrameRate() const
    {
        return _backgroundMaxFrameRate.load();
    }

    // Thread-safe. The next background polling iteration will render a frame
    // even if the configured frame deadline has not been reached yet.
    void requestFrame();

    // Main-thread only, during an active run. In draw, scene invalidation is
    // independent of presentation; while paused, refresh remains pending.
    void requestSceneFrame();
    bool isScenePaused() const;
    void pauseScene(const glm::vec4& clearColor = {0.f, 0.f, 0.f, 1.f});
    void resumeScene();

    // A non-null token is observed weakly; the caller must retain it until the
    // queued function should run. Releasing the last reference cancels the work.
    // For draw renderer settings, also capture a weak DefaultRenderLoopDelegate
    // and its rendererGeneration, then use withRenderer inside the operation.
    // safeUpdateScene drains GPU users but cannot make an old raw target valid.
    // setRenderer itself queues replacement for the next draw prepareFrame;
    // it is not committed synchronously by this queue.
    void safeUpdateScene(std::function<void()> fn, std::shared_ptr<SafeUpdateToken> token = nullptr)
    {
        {
            std::lock_guard lock(_safeUpdateSceneMutex);
            if (_stopping.load())
            {
                return;
            }
            _safeUpdateScene.push_back({std::move(fn), token, token != nullptr});
        }
        requestFrame();
    }

    void requestResizeEvent();

    enum class OperationStep { Present, PollGpu, Complete };

    // Main-thread steps run between frames, including while minimized. PollGpu
    // keeps pumping events without acquiring another potentially blocked drawable.
    void runExclusiveOperation(std::string message, std::function<OperationStep(ui::Loader&)> step,
        std::function<void(std::exception_ptr)> onComplete, glm::vec4 clearColor = {0.f, 0.f, 0.f, 1.f});

    // CPU-only worker with thread-safe loader updates and a stopped-boundary completion.
    void runBackgroundOperation(std::string message, std::function<void(ui::Loader*)> worker,
        std::function<void(std::exception_ptr)> onComplete, glm::vec4 clearColor = {0.f, 0.f, 0.f, 1.f});

    // The worker must not mutate a live scene or concurrently use the UI's GPU
    // queue/resources. Completion runs at the stopped main-thread boundary.
    // Workers are joined before execution cleanup, including exceptional exit.
    void asyncLoad(
        std::function<void(ui::Loader*)> loadFn,
        glm::vec4 clearColor = {0.f, 0.f, 0.f, 1.f},
        std::function<void(std::exception_ptr)> onComplete = nullptr);

  protected:
    WindowConfig _windowConfig;
    glm::uvec2 _windowSize{0, 0};

    bool _quit = false;
    uint64_t _pluginSession = 0;
    std::atomic<bool> _stopping{false};

    std::string _appId;

  private:
    const ApplicationMode _mode = ApplicationMode::Standalone;
    std::filesystem::path _sdkLibraryPath;
    std::shared_ptr<const db::LibrarySnapshot> _playerLibrary;
    std::shared_ptr<db::LibraryEditSession> _libraryEditor;

  protected:
    static MainLoop* _mainLoopInstance;

    std::unique_ptr<detail::GraphicsExecution> _execution;
    app::InputManager _inputManager;
    ui::UserInterface _userInterface;

    std::function<bool()> _onExitFunction = nullptr;

    std::vector<SafeUpdateSceneEntry> _safeUpdateScene;
    std::mutex _safeUpdateSceneMutex;

    ui::Loader _loader;
    std::shared_ptr<void> _operationLease;
    std::function<OperationStep(ui::Loader&)> _operationStep;
    std::function<void(std::exception_ptr)> _operationCompletion;
    bool _presentBeforeOperation = false;
    bool _resumeAfterOperation = false;
    OperationStep advanceOperation();

    std::mutex _mainThreadQueueMutex;
    std::queue<std::function<void()>> _mainThreadQueue;

    void drainMainThreadQueue();

    Shortcuts _shortcuts;

    bool _resizeRequested = false;

    bool _windowTitleDirty = true;
    std::string _windowTitleSuffix;
    bool _showSceneFpsInWindowTitle = true;

    std::atomic<bool> _backgroundFrameRateLimitEnabled{defaultBackgroundFrameRateLimitEnabled};
    bool _sceneFrameRateLimitsEnabled = false;
    double _foregroundSceneMaxFrameRate = defaultForegroundSceneMaxFrameRate;
    double _backgroundSceneMaxFrameRate = defaultBackgroundSceneMaxFrameRate;
    std::atomic<double> _backgroundMaxFrameRate{defaultBackgroundMaxFrameRate};
    std::atomic<bool> _frameRequested{false};

    bg2e::base::Timeout _timeout;

    void initMainLoopInstance();

    int32_t runInternal(Application* application, std::unique_ptr<detail::GraphicsExecution> execution);

    void executeSafeUpdateScene();
};

}
}
