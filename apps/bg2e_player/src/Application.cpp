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

#include "Application.hpp"
#include "AppDelegate.hpp"

#include <bg2e/app/MainLoop.hpp>
#include <bg2e/app/PreferencesStore.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/draw/RenderSettingsPreferences.hpp>
#include <bg2e/physics/SimulationDelegate.hpp>
#include <bg2e/ui/Button.hpp>
#include <bg2e/ui/GraphicsSettingsWindow.hpp>
#include <bg2e/ui/ModalDialog.hpp>
#include <bg2e/ui/UserInterfaceDelegate.hpp>

#include <algorithm>

namespace bg2e_player {
namespace {

class PlayerSimulation final : public bg2e::physics::SimulationDelegate {
public:
    void setInputPaused(bool paused)
    {
        _inputPaused = paused;
        if (paused)
        {
            _restoreMouse = relativeMouseMode();
            focusLost();
        }
        else if (_restoreMouse)
        {
            restoreCapture();
        }
    }

    void keyDown(const bg2e::app::KeyEvent& event) override
    {
        if (!_inputPaused && event.key() != bg2e::app::KeyEvent::KeyEscape)
        {
            SimulationDelegate::keyDown(event);
        }
    }

    void keyUp(const bg2e::app::KeyEvent& event) override
    {
        if (!_inputPaused && event.key() != bg2e::app::KeyEvent::KeyEscape)
        {
            SimulationDelegate::keyUp(event);
        }
    }

    void mouseButtonDown(int button, int x, int y) override
    {
        if (_inputPaused)
        {
            return;
        }
        if (button == 0)
        {
            restoreCapture();
        }
        SimulationDelegate::mouseButtonDown(button, x, y);
    }

    void mouseButtonUp(int button, int x, int y) override
    {
        if (!_inputPaused)
        {
            SimulationDelegate::mouseButtonUp(button, x, y);
        }
    }

    void mouseMove(int x, int y) override
    {
        if (!_inputPaused)
        {
            SimulationDelegate::mouseMove(x, y);
        }
    }

    void relativeMouseMove(int dx, int dy) override
    {
        if (!_inputPaused)
        {
            SimulationDelegate::relativeMouseMove(dx, dy);
        }
    }

    void mouseWheel(int dx, int dy) override
    {
        if (!_inputPaused)
        {
            SimulationDelegate::mouseWheel(dx, dy);
        }
    }

private:
    bool _inputPaused = false;
    bool _restoreMouse = false;
};

class PlayerUI final : public bg2e::ui::UserInterfaceDelegate {
public:
    PlayerUI(const std::shared_ptr<bg2e::draw::RenderSettingsPreferences>& preferences,
        const std::shared_ptr<PlayerSimulation>& simulation)
        : _simulation(simulation)
    {
        _graphics.bind(preferences);
        _graphics.close();
        _pauseMenu.setTitle("Paused");
    }

    void pause()
    {
        auto* loop = bg2e::app::MainLoop::current();
        if (!_simulation->isRunning() || loop->isScenePaused())
        {
            return;
        }
        loop->pauseScene();
        _simulation->setInputPaused(true);
        _opening = true;
    }

    void drawUI() override
    {
        if (_opening)
        {
            // A quick Escape press and release can arrive in the same frame.
            // Let the UI consume the opening key before the modal handles Escape.
            _opening = false;
            _pauseMenu.open();
            return;
        }
        if (!_pauseMenu.isOpen())
        {
            return;
        }

        bool resume = false;
        _pauseMenu.draw([&]
        {
            if (bg2e::ui::Button::button("Resume"))
            {
                resume = true;
            }
            if (bg2e::ui::Button::button("Graphics Settings"))
            {
                openGraphics();
            }
            if (bg2e::ui::Button::button("Quit"))
            {
                bg2e::app::MainLoop::current()->exit();
            }

            // Keep the settings window in the modal's input hierarchy.
            if (_graphics.isOpen())
            {
                _graphics.draw();
            }
        });

        if (resume || !_pauseMenu.isOpen())
        {
            _graphics.close();
            _pauseMenu.close();
            _simulation->setInputPaused(false);
            bg2e::app::MainLoop::current()->resumeScene();
        }
    }

private:
    void openGraphics()
    {
        const int viewportWidth = static_cast<int>(uiWidth());
        const int viewportHeight = static_cast<int>(uiHeight());
        const int sideSpace = viewportWidth / 2 - 120;
        const int width = sideSpace >= 420 ? std::min(620, sideSpace) : std::min(620, viewportWidth);
        const int height = std::min(740, viewportHeight);
        _graphics.setSize(width, height);
        _graphics.setPosition(viewportWidth - width, (viewportHeight - height) / 2);
        _graphics.open();
    }

    bool _opening = false;
    bg2e::ui::ModalDialog _pauseMenu;
    std::shared_ptr<PlayerSimulation> _simulation;
    bg2e::ui::GraphicsSettingsWindow _graphics;
};

}

void Application::init(int, char**)
{
    auto simulation = std::make_shared<PlayerSimulation>();
    auto delegate = std::make_shared<AppDelegate>(simulation);
    auto& store = bg2e::app::PreferencesStore::instance().preferences("draw.bg2e_player.graphics");
    _graphicsPreferences = std::make_shared<bg2e::draw::RenderSettingsPreferences>(&store);
    _graphicsPreferences->setAutomaticPersistence(true);
    _graphicsPreferences->setExcludeSceneSettingsFromAutomaticPersistence(true);
    _graphicsPreferences->setUseDefaultQualityPreset(true);
    _graphicsPreferences->connect(delegate);

    auto ui = std::make_shared<PlayerUI>(_graphicsPreferences, simulation);
    setSimulationDelegate(simulation);
    setRenderDelegate(delegate);
    setUiDelegate(ui);

    bg2e::app::Shortcuts::ShortcutData pause;
    pause.key = bg2e::app::KeyEvent::KeyEscape;
    pause.handler = [weak = std::weak_ptr<PlayerUI>(ui)]
    {
        if (auto active = weak.lock())
        {
            active->pause();
        }
    };
    bg2e::app::MainLoop::shortcuts().addShortcutMapper(pause);

    // Windows and Linux deliver Alt+F4 as a native window close request.
#ifdef BG2E_IS_MAC
    bg2e::app::Shortcuts::ShortcutData quit;
    quit.cmdOrCtrlModifier = true;
    quit.key = bg2e::app::KeyEvent::KeyQ;
    quit.handler = []
    {
        bg2e::app::MainLoop::current()->exit();
    };
    bg2e::app::MainLoop::shortcuts().addShortcutMapper(quit);
#endif
}

}
