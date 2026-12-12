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

#include <bg2e/app/MessageBox.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <SDL2/SDL.h>
#include <utility>
#include <bg2e/draw/FrameContext.hpp>

namespace bg2e_composer {

void AppDelegate::captureVisitor()
{
    if (_visitorCaptured || !_simulation->visitor())
    {
        return;
    }
    if (SDL_SetRelativeMouseMode(SDL_TRUE) != 0)
    {
        _previewMessage = SDL_GetError();
        return;
    }
    SDL_GetRelativeMouseState(nullptr, nullptr);
    _visitorCaptured = true;
}

void AppDelegate::releaseVisitor()
{
    if (_visitorCaptured)
    {
        SDL_SetRelativeMouseMode(SDL_FALSE);
        _visitorCaptured = false;
        _visitorKeys.clear();
        _jumpPending = false;
        _simulation->clearVisitorInput();
    }
}

void AppDelegate::visitorKey(bg2e::app::KeyEvent::Key key, bool pressed)
{
    using Key = bg2e::app::KeyEvent;
    using Input = bg2e::scene::FirstPersonControllerComponent;
    if (!_visitorCaptured)
    {
        return;
    }
    if (key == Key::KeyEscape)
    {
        releaseVisitor();
        return;
    }
    const auto binding = _simulation->visitor()->getComponent<Input>()->settings().jumpKey;
    const auto jump = binding == Input::JumpKey::Space ? Key::KeySpace :
        binding == Input::JumpKey::E ? Key::KeyE : Key::KeyJ;
    if (key == jump && pressed && !_visitorKeys[key])
    {
        _jumpPending = true;
    }
    _visitorKeys[key] = pressed;
}

void AppDelegate::updateVisitor()
{
    if (!_visitorCaptured)
    {
        return;
    }
    using Key = bg2e::app::KeyEvent;
    // A UI widget can consume key-up after the viewport received key-down.
    const auto* keyboard = SDL_GetKeyboardState(nullptr);
    for (auto& [key, pressed] : _visitorKeys)
    {
        if (key == Key::KeySpace || (key >= Key::KeyA && key <= Key::KeyZ))
        {
            const SDL_Keycode code = key == Key::KeySpace ? static_cast<SDL_Keycode>(SDLK_SPACE) :
                static_cast<SDL_Keycode>(key - Key::KeyA + SDLK_a);
            pressed = pressed && keyboard[SDL_GetScancodeFromKey(code)];
        }
    }
    int dx, dy;
    SDL_GetRelativeMouseState(&dx, &dy);
    const glm::vec2 axes(_visitorKeys[Key::KeyD] - _visitorKeys[Key::KeyA],
        _visitorKeys[Key::KeyS] - _visitorKeys[Key::KeyW]);
    _simulation->visitorInput(axes, glm::vec2(dx, dy), std::exchange(_jumpPending, false));
}

bool AppDelegate::startSimulation()
{
    if (_simulation || _volume || lightmapBakeActive())
    {
        _status = "Finish editing or baking before starting simulation";
        return false;
    }
    try
    {
        // Called after interaction cancellation and history settlement in prepareFrame.
        _simulation = std::make_unique<SimulationSession>(scene());
        _overlay->setCollidersEnabled(false);
        setScene(_simulation->preview);
        DefaultRenderLoopDelegate::prepareFrame();
        if (auto* controller = _stage->orbitCamera())
        {
            controller->cancelInput();
        }
        ++_workspaceInputEpoch;
        _transformKeys.clear();
        _spaceNavigation = false;
        synchronizeSceneTransformGizmo();
        _status = "Simulation running";
        return true;
    }
    catch (const std::exception& error)
    {
        if (_simulation)
        {
            // The UI has not switched yet. Preserve the originating workspace.
            setScene(_simulation->authored);
            DefaultRenderLoopDelegate::prepareFrame();
            releaseSimulation();
        }
        _status = std::string("Cannot start simulation: ") + error.what();
        bg2e::app::MessageBox::showError("Simulation", _status);
        return false;
    }
}

void AppDelegate::update(const bg2e::draw::FrameContext& frame)
{
    if (!_simulation)
    {
        DefaultRenderLoopDelegate::update(frame);
        return;
    }
    try
    {
        updateVisitor();
        _simulation->advance(frame.sceneDeltaSeconds);
        DefaultRenderLoopDelegate::update(frame);
    }
    catch (const std::exception& error)
    {
        // Scene attachment and resource retirement must wait until pre-acquisition.
        _simulationError = error.what();
        requestSceneFrame();
    }
}

void AppDelegate::stopSimulation()
{
    if (!_simulation)
    {
        return;
    }
    // This replacement drains outstanding rendering before releasing any leases.
    setScene(_simulation->authored);
    DefaultRenderLoopDelegate::prepareFrame();
    releaseSimulation();
    ++_workspaceInputEpoch;
    synchronizeSceneTransformGizmo();
    if (_simulationStopped)
    {
        _simulationStopped();
    }
    _status = "Simulation stopped";
    if (!_simulationError.empty())
    {
        _status += ": " + _simulationError;
        _simulationError.clear();
        bg2e::app::MessageBox::showError("Simulation", _status);
    }
    requestSceneFrame();
}

void AppDelegate::releaseSimulation()
{
    if (_simulation)
    {
        releaseVisitor();
        auto preview = _simulation->preview;
        _previewAction = {};
        _previewMessage.clear();
        _simulation.reset();
        _overlay->setCollidersEnabled(true);
        _stage->discardCandidate(preview);
    }
}

}
