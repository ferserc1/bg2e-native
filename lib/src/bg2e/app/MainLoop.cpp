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

#include <bg2e/scene/UIInteractionComponent.hpp>
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/draw/DefaultRenderLoopDelegate.hpp>
#include <bg2e/physics/SimulationDelegate.hpp>
#include <bg2e/base/CpuProfile.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/db/LibraryEditSession.hpp>
#include <bg2e/app/PreferencesStore.hpp>
#include <bg2e/app/SDLUtils.hpp>
#include <bg2e/gpu/Backend.hpp>
#include <bg2e/plugin/PluginManager.hpp>
#include <bg2e/base/Log.hpp>
#include <bg2e/ui/ModalDialog.hpp>

#include "detail/GraphicsExecution.hpp"
#include "../scene/SceneConfiguration.hpp"
#include <bg2e/json/JsonParser.hpp>
#include <fstream>

#ifdef BG2E_LINUX

#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>

#else

#include <SDL.h>

#endif

#include <iostream>

#include <algorithm>
#include <bitset>
#include <cmath>
#include <deque>
#include <iomanip>
#include <future>
#include <sstream>
#include <thread>
#include <stdexcept>

namespace bg2e {
namespace app {

static const char preferencesContext[] = "app";
static constexpr char showSceneFpsKey[] = "showSceneFpsInWindowTitle";
static constexpr bool defaultShowSceneFps = true;

static std::shared_ptr<scene::UIInteractionComponent> activeInteraction(Application& application)
{
    auto simulation = application.simulationDelegate();
    auto* current = simulation ? simulation->scene() : nullptr;
    // Composer runs its own preview session on the displayed scene.
    if (!current)
    {
        if (auto* renderer = dynamic_cast<draw::DefaultRenderLoopDelegate*>(application.renderDelegate().get()))
        {
            auto root = renderer->scene();
            current = root ? root->scene() : nullptr;
        }
    }
    return current ? scene::UIInteractionComponent::active(*current) : nullptr;
}

SDL_Window* createSDLWindow(const WindowConfig& cfg, gpu::WindowType windowType)
{
    // Position
    int xpos = (cfg.x < 0) ? SDL_WINDOWPOS_CENTERED : cfg.x;
    int ypos = (cfg.y < 0) ? SDL_WINDOWPOS_CENTERED : cfg.y;

    // SDL flags derived from WindowConfig
    Uint32 flags = windowType == gpu::WindowType::Metal
                       ? SDL_WINDOW_METAL
                       : SDL_WINDOW_VULKAN;

    if (cfg.resizable)
    {
        flags |= SDL_WINDOW_RESIZABLE;
    }
    if (!cfg.decorated)
    {
        flags |= SDL_WINDOW_BORDERLESS;
    }
    if (cfg.alwaysOnTop)
    {
        flags |= SDL_WINDOW_ALWAYS_ON_TOP;
    }

    // States
    if (cfg.isFullscreen)
    {
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    if (cfg.isMaximized)
    {
        flags |= SDL_WINDOW_MAXIMIZED;
    }

    auto width = cfg.width;
    auto height = cfg.height;
    if (cfg.persistentSize)
    {
        auto appPreferences = PreferencesStore::instance().preferences(preferencesContext);
        auto windowSize = appPreferences.get("windowSize", glm::vec2(
                                                               static_cast<float>(width),
                                                               static_cast<float>(height)));
        width = static_cast<int>(windowSize.x);
        height = static_cast<int>(windowSize.y);
    }

    SDL_Window* window = SDL_CreateWindow(
        cfg.title.c_str(),
        xpos,
        ypos,
        width,
        height,
        flags);

    if (!window)
    {
        throw std::runtime_error(
            std::string("Failed to create SDL window: ") + SDL_GetError());
    }

    return window;
}

MainLoop* MainLoop::_mainLoopInstance = nullptr;

void MainLoop::initMainLoopInstance()
{
    if (MainLoop::_mainLoopInstance)
    {
        throw std::runtime_error("Fatal Error: Multiple instances of MainLoop created. MainLoop instance can only be created once. You can access existing MainLoop instance through the static MainLoop::current() method.");
    }
    MainLoop::_mainLoopInstance = this;
}

MainLoop::MainLoop(const std::string& appId)
    : _appId{appId}
{
    initMainLoopInstance();
}

MainLoop::MainLoop(std::string&& appId)
    : _appId{appId}
{
    initMainLoopInstance();
}

std::filesystem::path MainLoop::sdkScenePath(std::filesystem::path* configFile) const
{
    namespace fs = std::filesystem;
    if (configFile)
    {
        configFile->clear();
    }
    if (_mode == ApplicationMode::Standalone)
    {
        return {};
    }
    try
    {
        const auto config = scene::detail::runtimeSceneConfig();
        if (config.empty())
        {
            return {};
        }
        std::ifstream input(config, std::ios::binary);
        auto data = input ? json::JsonParser(&input).parse() : nullptr;
        if (!data || !data->isObject())
        {
            bg2e_log_error << "Invalid scene configuration: " << config.string() << bg2e_log_end;
            return {};
        }
        const auto& fields = data->objectValue();
        const auto it = fields.find("searchPath");
        const auto directory = it == fields.end() ? config.parent_path() :
            it->second && it->second->isString() ?
                scene::detail::sceneDirectory(config, it->second->stringValue()) : fs::path{};
        if (directory.empty())
        {
            bg2e_log_error << "Invalid searchPath in " << config.string() << bg2e_log_end;
            return {};
        }
        if (configFile)
        {
            *configFile = config;
        }
        return directory;
    }
    catch (const std::exception& error)
    {
        bg2e_log_error << "Cannot resolve SDK scene path: " << error.what() << bg2e_log_end;
    }
    return {};
}

MainLoop::MainLoop(std::string appId, ApplicationMode mode)
    : _appId(std::move(appId)), _mode(mode)
{
    initMainLoopInstance();
    try
    {
        if (_mode != ApplicationMode::Standalone)
        {
            _sdkLibraryPath = base::PlatformTools::defaultLibraryPath();
            auto snapshot = db::LibrarySnapshot::open(_sdkLibraryPath);
            if (_mode == ApplicationMode::SdkComposer)
            {
                _libraryEditor = std::make_shared<db::LibraryEditSession>(std::move(snapshot));
            }
            else
            {
                _playerLibrary = std::move(snapshot);
            }
        }
    }
    catch (...)
    {
        _mainLoopInstance = nullptr;
        throw;
    }
}

std::shared_ptr<const db::LibrarySnapshot> MainLoop::librarySnapshot() const
{
    return _libraryEditor ? _libraryEditor->snapshot() : _playerLibrary;
}

MainLoop::~MainLoop()
{
    if (MainLoop::_mainLoopInstance == this)
    {
        _mainLoopInstance = nullptr;
    }
}

int32_t MainLoop::run(app::Application* application)
{
    if (!application)
    {
        throw std::invalid_argument("MainLoop::run: application must not be null.");
    }
    return run(application, draw::EngineConfig{});
}

int32_t MainLoop::run(app::Application* application, const draw::EngineConfig& config)
{
    if (!application)
    {
        throw std::invalid_argument("MainLoop::run: application must not be null.");
    }
    if (_execution || _pluginSession)
    {
        throw std::logic_error("MainLoop::run cannot be nested on the same loop");
    }
    _stopping.store(false);
    auto& plugins = plugin::PluginManager::get();
    const auto session = plugins.beginSession();
    struct PluginSession {
        plugin::PluginManager& manager;
        plugin::SessionId id;
        std::atomic<bool>& stopping;
        bool successful = false;

        ~PluginSession()
        {
            stopping.store(true);
            manager.finishSession(id, successful ? plugin::UnloadReason::Shutdown
                : plugin::UnloadReason::StartupFailure);
            manager.collect();
        }
    } pluginSession{plugins, session, _stopping};
    const auto discovery = plugins.discover(session);
    if (discovery.status != plugin::LoadStatus::Loaded)
    {
        try
        {
            bg2e_log_warning << "Plugin discovery: " << discovery.message << bg2e_log_end;
        }
        catch (...)
        {
        }
    }
    _pluginSession = session;
    try
    {
        const auto result = runInternal(application, detail::createDrawGraphicsExecution(config));
        pluginSession.successful = true;
        _pluginSession = 0;
        return result;
    }
    catch (...)
    {
        _pluginSession = 0;
        throw;
    }
}

int32_t MainLoop::runInternal(app::Application* application, std::unique_ptr<detail::GraphicsExecution> execution)
{
    execution->validate(*application);
    execution->ensureRuntimeAvailable();
    execution->prepare(_appId);

#ifdef BG2E_IS_MAC
    SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "0");
#endif

    initSdlVideoDriver();
    SDL_Init(SDL_INIT_VIDEO);

    _showSceneFpsInWindowTitle = PreferencesStore::instance().preferences("ui").get(
        showSceneFpsKey, defaultShowSceneFps);
    auto window = createSDLWindow(_windowConfig, execution->windowType());
    if (!window)
    {
        throw std::runtime_error(std::string("Failed to create application window: ") + SDL_GetError());
    }
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> windowOwner(window, SDL_DestroyWindow);

    _execution = std::move(execution);
    struct ExecutionCleanup {
        std::unique_ptr<detail::GraphicsExecution>& execution;
        glm::uvec2& windowSize;
        ui::UserInterface& userInterface;
        Application& application;
        plugin::SessionId session;
        MainLoop& loop;
        bool successful = false;

        ~ExecutionCleanup()
        {
            loop._stopping.store(true);
            // Capture jobs retire outstanding GPU work on destruction. CPU jobs
            // join without depending on another event-loop iteration.
            loop._operationStep = {};
            loop._operationCompletion = {};
            loop._operationLease.reset();

            std::vector<SafeUpdateSceneEntry> updates;
            {
                std::lock_guard lock(loop._safeUpdateSceneMutex);
                updates.swap(loop._safeUpdateScene);
            }
            updates.clear();
            for (;;)
            {
                std::function<void()> completion;
                {
                    std::lock_guard lock(loop._mainThreadQueueMutex);
                    if (loop._mainThreadQueue.empty())
                    {
                        break;
                    }
                    completion = std::move(loop._mainThreadQueue.front());
                    loop._mainThreadQueue.pop();
                }
                // Destroy captures outside the mutex and without allocating.
            }

            base::CpuProfiler::stop();
            userInterface.clearFrameOverride();
            if (execution)
            {
                auto& plugins = plugin::PluginManager::get();
                const auto reason = successful ? plugin::UnloadReason::Shutdown
                    : plugin::UnloadReason::StartupFailure;
                plugins.stopSession(session);
                bool stopped = false;
                try
                {
                    execution->waitIdle();
                    stopped = true;
                }
                catch (...)
                {
                }
                plugins.prepareSession(session, {execution->graphicsEngine(), stopped}, reason);
                try
                {
                    application.preparePluginShutdown();
                }
                catch (...)
                {
                }
                try
                {
                    execution->cleanupClients();
                }
                catch (...)
                {
                }
                plugins.retireSession(session);
                try
                {
                    execution->cleanup();
                }
                catch (...)
                {
                }
                execution.reset();
            }
            windowSize = glm::uvec2{0, 0};
        }
    } executionCleanup{_execution, _windowSize, _userInterface, *application, _pluginSession, *this};
    int logicalWidth = 0;
    int logicalHeight = 0;
    SDL_GetWindowSize(window, &logicalWidth, &logicalHeight);
    _windowSize = glm::uvec2{static_cast<uint32_t>(std::max(logicalWidth, 0)),
        static_cast<uint32_t>(std::max(logicalHeight, 0))};
    auto displayedTitle = _windowConfig.title;
    _execution->initialize(window, *application, _userInterface);

    _inputManager.setDelegate(application->inputDelegate());

    SDL_Event event;
    bool quit = false;
    bool stopRendering = false;
    bool resizing = false;
    bool isForeground = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    auto minResizeInterval = 500;
    constexpr auto backgroundPollInterval = std::chrono::milliseconds(50);
    std::chrono::steady_clock::time_point lastResizeEventTime;

    // Initialize the graphics resources before executing the first frame
    _execution->initializeScene();
    auto lastRenderedFrameTime = std::chrono::steady_clock::now();
    auto nextBackgroundFrame = lastRenderedFrameTime;
    using Clock = std::chrono::steady_clock;
    std::deque<std::pair<Clock::time_point, uint64_t>> fpsSamples;
    std::string fpsText;
    _windowTitleDirty = true;
    const auto windowId = SDL_GetWindowID(window);
    int storeWidth = _windowConfig.width;
    int storeHeight = _windowConfig.height;
    bool modalWasBlocking = false;
    bool interactionEscape = false;
    std::bitset<SDL_NUM_SCANCODES> reservedKeys;

    while (!quit)
    {
        {
            const bool modalBlocking = ui::ModalDialog::blocksInput();
            if (modalBlocking && !modalWasBlocking)
            {
                _shortcuts.resetModifiers();
                _inputManager.focusLost();
                int keyCount = 0;
                const auto* heldKeys = SDL_GetKeyboardState(&keyCount);
                for (std::size_t index = 0; index < std::min(reservedKeys.size(), std::size_t(keyCount)); ++index)
                {
                    if (heldKeys[index])
                    {
                        reservedKeys.set(index);
                    }
                }
            }
            modalWasBlocking = modalBlocking;
            const bool previousForeground = isForeground;
            base::CpuProfileScope profile("app.events");
            while (SDL_PollEvent(&event) != 0)
            {
                // Recovery is independent of whether the UI consumes the input.
                if ((event.type == SDL_KEYDOWN && event.key.windowID == windowId) ||
                    (event.type == SDL_TEXTINPUT && event.text.windowID == windowId) ||
                    (event.type == SDL_TEXTEDITING && event.edit.windowID == windowId) ||
                    (event.type == SDL_MOUSEBUTTONDOWN && event.button.windowID == windowId))
                {
                    isForeground = true;
                }

                if (event.type == SDL_QUIT)
                {
                    if (_onExitFunction)
                    {
                        quit = _onExitFunction();
                    }
                    else
                    {
                        quit = true;
                    }
                }
                else if (event.type == SDL_DROPFILE)
                {
                    std::string pathStr(event.drop.file);
                    SDL_free(event.drop.file);

                    if (!_operationStep && !modalBlocking)
                    {
                        application->inputDelegate()->fileDropped(std::filesystem::path(pathStr));
                    }
                }
                else if (event.type == SDL_WINDOWEVENT &&
                         event.window.event == SDL_WINDOWEVENT_MINIMIZED)
                {
                    stopRendering = true;
                }
                else if (event.type == SDL_WINDOWEVENT &&
                         event.window.event == SDL_WINDOWEVENT_RESTORED)
                {
                    stopRendering = false;
                    nextBackgroundFrame = std::chrono::steady_clock::now();
                    requestFrame();
                }
                else if (event.type == SDL_WINDOWEVENT &&
                         event.window.windowID == windowId &&
                         event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
                {
                    isForeground = true;
                }
                else if (event.type == SDL_WINDOWEVENT &&
                         event.window.windowID == windowId &&
                         event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                {
                    isForeground = false;
                    _shortcuts.resetModifiers();
                    _inputManager.focusLost();
                    nextBackgroundFrame = std::chrono::steady_clock::now();
                    requestFrame();
                }
                else if ((event.type == SDL_WINDOWEVENT &&
                          event.window.event == SDL_WINDOWEVENT_RESIZED) ||
                         _resizeRequested)
                {
                    int w, h;
                    SDL_GetWindowSize(window, &w, &h);
                    _windowSize = glm::uvec2{static_cast<uint32_t>(std::max(w, 0)),
                        static_cast<uint32_t>(std::max(h, 0))};
                    storeWidth = w;
                    storeHeight = h;
                    application->uiDelegate()->_viewportWidth = static_cast<uint32_t>(w);
                    application->uiDelegate()->_viewportHeight = static_cast<uint32_t>(h);

                    lastResizeEventTime = std::chrono::steady_clock::now();
                    if (!resizing)
                    {
                        _execution->requestResize();
                        resizing = true;
                    }
                    _resizeRequested = false;
                }
                else if (!_operationStep && (event.type == SDL_KEYUP || event.type == SDL_KEYDOWN))
                {
                    auto station = activeInteraction(*application);
                    // Consume both edges before application shortcuts can pause or stop the session.
                    if (event.key.keysym.sym == SDLK_ESCAPE)
                    {
                        if (event.type == SDL_KEYDOWN && !event.key.repeat)
                        {
                            interactionEscape = !modalBlocking && station;
                            if (interactionEscape)
                            {
                                station->keyDown(KeyEvent::KeyEscape);
                            }
                        }
                        if (interactionEscape)
                        {
                            interactionEscape = event.type != SDL_KEYUP;
                            continue;
                        }
                    }
                    const auto bg2eEvent = KeyEvent::fromSDLEvent(event);
                    if (station && bg2eEvent.key() == station->freeLookKey())
                    {
                        if (event.type == SDL_KEYUP)
                        {
                            station->keyUp(bg2eEvent);
                        }
                        else if (!modalBlocking && !event.key.repeat)
                        {
                            station->keyDown(bg2eEvent);
                        }
                    }
                    const auto scancode = static_cast<std::size_t>(event.key.keysym.scancode);
                    const bool tracked = scancode < reservedKeys.size();
                    // Let the window UI receive keyboard and text events, but keep
                    // shortcuts from firing even if the interaction ends before key-up.
                    const bool reserved = modalBlocking || station;
                    const bool suppress = reserved || (tracked && reservedKeys[scancode] &&
                        (event.type == SDL_KEYUP || event.key.repeat != 0));
                    if (tracked && (reserved || event.type == SDL_KEYUP || event.key.repeat == 0))
                    {
                        reservedKeys.set(scancode, reserved && event.type == SDL_KEYDOWN);
                    }
                    if (!suppress)
                    {
                        if (event.key.state == SDL_PRESSED)
                        {
                            _inputManager.keyDown(bg2eEvent);
                            _shortcuts.keyDown(bg2eEvent);
                        }
                        else if (event.key.state == SDL_RELEASED)
                        {
                            _inputManager.keyUp(bg2eEvent);
                            _shortcuts.keyUp(bg2eEvent);
                        }
                    }
                }
                else if (!_operationStep && !modalBlocking &&
                    (event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP))
                {
                    int x, y;
                    SDL_GetMouseState(&x, &y);

                    if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP)
                    {
                        auto button = event.button.button == SDL_BUTTON_LEFT ? 0 : event.button.button == SDL_BUTTON_MIDDLE ? 1
                                                                                                                            : 2;
                        if (event.button.state == SDL_PRESSED)
                        {
                            _inputManager.mouseButtonDown(button, x, y);
                        }
                        else
                        {
                            _inputManager.mouseButtonUp(button, x, y);
                        }
                    }
                    else if (InputDelegate::relativeMouseMode())
                    {
                        _inputManager.relativeMouseMove(event.motion.xrel, event.motion.yrel);
                    }
                    else
                    {
                        _inputManager.mouseMove(x, y);
                    }
                }
                else if (!_operationStep && !modalBlocking && event.type == SDL_MOUSEWHEEL)
                {
                    _inputManager.mouseWheel(event.wheel.x, event.wheel.y);
                }

                if (!quit && _execution->userInterfaceReady())
                {
                    _userInterface.processEvent(&event);
                }
            }
            if (SDL_GetKeyboardFocus() == window)
            {
                isForeground = true;
            }
            if (isForeground && !previousForeground)
            {
                lastRenderedFrameTime = Clock::now();
                requestFrame();
            }
        }

        if (!quit)
        {
            // Scene mutations queued before or during an exclusive operation
            // belong to the next idle boundary, after its snapshot is released.
            if (!_operationStep)
            {
                executeSafeUpdateScene();
            }

            drainMainThreadQueue();

            _timeout.executeTimers();

            if (resizing)
            {
                auto now = std::chrono::steady_clock::now();
                if (now - lastResizeEventTime > std::chrono::milliseconds(minResizeInterval))
                {
                    resizing = false;
                }
            }

            const auto titleTime = Clock::now();
            if (_showSceneFpsInWindowTitle)
            {
                const auto sceneCount = _execution->renderedSceneCount();
                if (!fpsSamples.empty() && sceneCount < fpsSamples.back().second)
                {
                    fpsSamples.clear();
                    fpsText.clear();
                    _windowTitleDirty = true;
                }
                if (fpsSamples.empty() || titleTime - fpsSamples.back().first >= std::chrono::seconds(1))
                {
                    fpsSamples.emplace_back(titleTime, sceneCount);
                    while (fpsSamples.size() > 2 && titleTime - fpsSamples[1].first >= std::chrono::seconds(4))
                    {
                        fpsSamples.pop_front();
                    }
                    if (fpsSamples.size() > 1)
                    {
                        const auto& [start, count] = fpsSamples.front();
                        const auto fps = (sceneCount - count) /
                            std::chrono::duration<double>(titleTime - start).count();
                        std::ostringstream label;
                        label << std::fixed << std::setprecision(fps > 0.0 && fps < 1.0 ? 1 : 0)
                              << fps << " fps";
                        auto text = label.str();
                        if (fpsText != text)
                        {
                            fpsText = std::move(text);
                            _windowTitleDirty = true;
                        }
                    }
                }
            }
            else if (!fpsSamples.empty())
            {
                fpsSamples.clear();
                fpsText.clear();
                _windowTitleDirty = true;
            }
            if (_windowTitleDirty)
            {
                auto title = _windowConfig.title;
                for (const auto* suffix : {&_windowTitleSuffix, &fpsText})
                {
                    if (!suffix->empty())
                    {
                        title += " - " + *suffix;
                    }
                }
                if (title != displayedTitle)
                {
                    SDL_SetWindowTitle(window, title.c_str());
                    displayedTitle = std::move(title);
                }
                _windowTitleDirty = false;
            }

            if (_operationStep && advanceOperation() == OperationStep::PollGpu)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                continue;
            }

            if (stopRendering)
            {
                std::this_thread::sleep_for(backgroundPollInterval);
                continue;
            }

            const auto frameTime = std::chrono::steady_clock::now();
            const bool limitBackgroundFrameRate =
                !_sceneFrameRateLimitsEnabled && !isForeground && _backgroundFrameRateLimitEnabled.load();
            if (_sceneFrameRateLimitsEnabled)
            {
                _execution->setSceneMaxFrameRate(isForeground
                    ? _foregroundSceneMaxFrameRate : _backgroundSceneMaxFrameRate);
            }
            const bool frameRequested = _frameRequested.exchange(false);

            if (limitBackgroundFrameRate && !frameRequested && frameTime < nextBackgroundFrame)
            {
                const auto remaining = nextBackgroundFrame - frameTime;
                std::this_thread::sleep_for(std::min(remaining,
                                                     std::chrono::duration_cast<std::chrono::steady_clock::duration>(backgroundPollInterval)));
                continue;
            }

            const auto delta = std::chrono::duration<float, std::milli>(
                frameTime - lastRenderedFrameTime);
            lastRenderedFrameTime = frameTime;

            _execution->frame(delta.count(), !resizing);

            if (limitBackgroundFrameRate)
            {
                const auto fps = _backgroundMaxFrameRate.load();
                const auto period = std::chrono::duration<double>(1.0 / fps);
                nextBackgroundFrame = std::chrono::steady_clock::now() +
                                      std::chrono::duration_cast<std::chrono::steady_clock::duration>(period);
            }
        }
    }

    _timeout.executeExitTimers();

    if (_windowConfig.persistentSize)
    {
        auto appPreferences = PreferencesStore::instance().preferences(preferencesContext);
        appPreferences.set("windowSize", glm::vec2{storeWidth, storeHeight});
    }

    executionCleanup.successful = true;

    return 0;
}

void MainLoop::exit()
{
    SDL_Event event;
    event.type = SDL_QUIT;
    SDL_PushEvent(&event);
}

void MainLoop::setWindowTitle(std::string title)
{
    _windowConfig.title = std::move(title);
    _windowTitleDirty = true;
}

void MainLoop::setWindowTitleSuffix(std::string suffix)
{
    _windowTitleSuffix = std::move(suffix);
    _windowTitleDirty = true;
}

void MainLoop::setShowSceneFpsInWindowTitle(bool enabled)
{
    auto& preferences = PreferencesStore::instance().preferences("ui");
    preferences.set(showSceneFpsKey, enabled);
    preferences.save();
    _showSceneFpsInWindowTitle = enabled;
}

void MainLoop::restoreWindowTitleDefaults()
{
    setShowSceneFpsInWindowTitle(defaultShowSceneFps);
}

void MainLoop::restoreFrameRateDefaults(bool sceneOnly)
{
    if (sceneOnly)
    {
        setSceneFrameRateLimits(defaultForegroundSceneMaxFrameRate, defaultBackgroundSceneMaxFrameRate);
    }
    else
    {
        setBackgroundFrameRateLimitEnabled(defaultBackgroundFrameRateLimitEnabled);
        setBackgroundMaxFrameRate(defaultBackgroundMaxFrameRate);
    }
}

void MainLoop::setBackgroundFrameRateLimitEnabled(bool enabled)
{
    _backgroundFrameRateLimitEnabled.store(enabled);
    requestFrame();
}

void MainLoop::setSceneFrameRateLimits(double foregroundFps, double backgroundFps)
{
    if (!std::isfinite(foregroundFps) || foregroundFps < 0.0 ||
        !std::isfinite(backgroundFps) || backgroundFps < 0.0)
    {
        throw std::invalid_argument("Scene frame rate limits must be finite and nonnegative");
    }
    _sceneFrameRateLimitsEnabled = true;
    _foregroundSceneMaxFrameRate = foregroundFps;
    _backgroundSceneMaxFrameRate = backgroundFps;
    requestFrame();
}

void MainLoop::setBackgroundMaxFrameRate(double fps)
{
    if (!std::isfinite(fps) || fps <= 0.0)
    {
        throw std::invalid_argument("Background maximum frame rate must be finite and greater than zero.");
    }
    _backgroundMaxFrameRate.store(fps);
    requestFrame();
}

void MainLoop::requestFrame()
{
    _frameRequested.store(true);
}

void MainLoop::requestSceneFrame()
{
    if (!_execution)
    {
        throw std::logic_error("MainLoop::requestSceneFrame requires an active run.");
    }
    _execution->requestSceneFrame();
    requestFrame();
}

bool MainLoop::isScenePaused() const
{
    return _execution && _execution->isScenePaused();
}

void MainLoop::pauseScene(const glm::vec4& clearColor)
{
    if (!_execution)
    {
        throw std::logic_error("MainLoop::pauseScene requires an active run.");
    }
    _execution->pauseScene(clearColor);
    requestFrame();
}

void MainLoop::resumeScene()
{
    if (!_execution)
    {
        throw std::logic_error("MainLoop::resumeScene requires an active run.");
    }
    _execution->resumeScene();
    requestFrame();
}

void MainLoop::requestResizeEvent()
{
    _resizeRequested = true;
    requestFrame();
}

void MainLoop::executeSafeUpdateScene()
{
    std::vector<SafeUpdateSceneEntry> local;
    {
        std::lock_guard lock(_safeUpdateSceneMutex);
        if (_safeUpdateScene.empty())
        {
            return;
        }
        std::swap(local, _safeUpdateScene);
    }
    // The execution exists only during an active run; outside a run there is
    // no GPU work in flight to wait for.
    if (_execution)
    {
        base::CpuProfileScope profile("app.waitIdle.safeSceneUpdate");
        base::CpuProfileScope::count("app.safeSceneUpdatesWaiting", local.size());
        _execution->waitIdle();
    }
    bool updated = false;
    for (auto& entry : local)
    {
        if (!entry.hasToken)
        {
            entry.function();
            updated = true;
            continue;
        }

        auto token = entry.token.lock();
        if (token && token->alive->load())
        {
            entry.function();
            updated = true;
        }
    }
    if (updated && _execution)
    {
        requestSceneFrame();
    }
}

void MainLoop::drainMainThreadQueue()
{
    std::queue<std::function<void()>> local;
    {
        std::lock_guard lock(_mainThreadQueueMutex);
        if (_mainThreadQueue.empty())
        {
            return;
        }
        std::swap(local, _mainThreadQueue);
    }
    while (!local.empty())
    {
        local.front()();
        local.pop();
    }
}

void MainLoop::runExclusiveOperation(std::string message, std::function<OperationStep(ui::Loader&)> step,
    std::function<void(std::exception_ptr)> onComplete, glm::vec4 clearColor)
{
    if (!_execution || _stopping.load() || _operationStep || !step)
    {
        throw std::logic_error("Exclusive operation requires an idle, active main loop");
    }
    auto lease = plugin::PluginManager::get().registryReadLease();
    _shortcuts.resetModifiers();
    _inputManager.focusLost();
    _loader.setMessage(message);
    _loader.setProgress(0);
    _resumeAfterOperation = !_execution->isScenePaused();
    if (_execution->userInterfaceReady())
    {
        _userInterface.setFrameOverride([this]
        {
            _loader.draw();
        });
    }
    if (_resumeAfterOperation)
    {
        _execution->pauseScene(clearColor);
    }
    _operationLease = std::move(lease);
    _operationStep = std::move(step);
    _operationCompletion = std::move(onComplete);
    _presentBeforeOperation = true;
    requestFrame();
}

MainLoop::OperationStep MainLoop::advanceOperation()
{
    if (std::exchange(_presentBeforeOperation, false))
    {
        return OperationStep::Present;
    }
    std::exception_ptr error;
    try
    {
        auto result = _operationStep(_loader);
        if (result != OperationStep::Complete)
        {
            if (result == OperationStep::Present)
            {
                requestFrame();
            }
            return result;
        }
    }
    catch (...)
    {
        error = std::current_exception();
    }
    auto lease = std::move(_operationLease);
    _operationStep = {};
    auto complete = std::move(_operationCompletion);
    if (_execution->userInterfaceReady())
    {
        _userInterface.clearFrameOverride();
    }
    if (_resumeAfterOperation)
    {
        _execution->resumeScene();
    }
    if (complete)
    {
        complete(error);
    }
    requestFrame();
    return OperationStep::Complete;
}

void MainLoop::asyncLoad(std::function<void(ui::Loader*)> loadFn, glm::vec4 clearColor,
    std::function<void(std::exception_ptr)> onComplete)
{
    runBackgroundOperation("Loading...", std::move(loadFn), std::move(onComplete), clearColor);
}

void MainLoop::runBackgroundOperation(std::string message, std::function<void(ui::Loader*)> worker,
    std::function<void(std::exception_ptr)> onComplete, glm::vec4 clearColor)
{
    auto task = std::make_shared<std::future<void>>();
    runExclusiveOperation(std::move(message), [fn = std::move(worker), task](ui::Loader& loader) mutable
    {
        if (!task->valid())
        {
            *task = std::async(std::launch::async, [work = std::move(fn), &loader]() mutable
            {
                work(&loader);
            });
        }
        if (task->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        {
            return OperationStep::Present;
        }
        task->get();
        return OperationStep::Complete;
    }, [this, complete = std::move(onComplete)](std::exception_ptr error)
    {
        if (complete)
        {
            // Preserve asyncLoad's stopped boundary and hand off to incremental
            // resource loading before the next scene frame.
            try
            {
                _execution->waitIdle();
            }
            catch (...)
            {
                error = std::current_exception();
            }
            complete(error);
        }
    }, clearColor);
}

}
}
