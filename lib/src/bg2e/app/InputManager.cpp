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

#include <bg2e/app/InputManager.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/base/Log.hpp>

#include <SDL2/SDL.h>

#include <imgui.h>

namespace bg2e {
namespace app {

glm::vec2 InputManager::normalizedCursorPosition(uint32_t viewportWidth, uint32_t viewportHeight)
{
    int x, y;
    SDL_GetMouseState(&x, &y);

    float nx = static_cast<float>(x) / static_cast<float>(viewportWidth);
    float ny = static_cast<float>(y) / static_cast<float>(viewportHeight);

    return glm::vec2{nx * 2.0f - 1.0f, ny * 2.0f - 1.0f};
}

namespace {
uint64_t mouseRevision = 0;
}

uint64_t InputDelegate::relativeMouseRevision()
{
    return mouseRevision;
}

bool InputDelegate::setRelativeMouseMode(bool enabled)
{
    if (enabled && !SDL_WasInit(SDL_INIT_VIDEO))
    {
        return false;
    }
    if (SDL_SetRelativeMouseMode(enabled ? SDL_TRUE : SDL_FALSE) != 0)
    {
        bg2e_log_warning << "Could not change relative mouse mode: " << SDL_GetError() << bg2e_log_end;
        return false;
    }
    ++mouseRevision;
    return true;
}

bool InputDelegate::relativeMouseMode()
{
    return SDL_GetRelativeMouseMode() == SDL_TRUE;
}

void InputManager::relativeMouseMove(int dx, int dy)
{
    if (_delegate)
    {
        _delegate->relativeMouseMove(dx, dy);
    }
}

void InputManager::focusLost()
{
    _sceneMouseButtons = 0;
    if (_delegate)
    {
        _delegate->focusLost();
    }
    // A simulation delegate releases through the scene graph. Also cover
    // applications without a delegate or with custom focus handling.
    if (InputDelegate::relativeMouseMode())
    {
        InputDelegate::setRelativeMouseMode(false);
    }
}


void InputManager::keyDown(const KeyEvent& event)
{
    ImGuiIO& io = ImGui::GetIO();
    if (_delegate && (!io.WantCaptureKeyboard || InputDelegate::relativeMouseMode() ||
        (event.key() == KeyEvent::KeyEscape && _delegate->mouseInputCaptured())))
    {
        _delegate->keyDown(event);
    }
}

void InputManager::keyUp(const KeyEvent& event)
{
    ImGuiIO& io = ImGui::GetIO();
    if (_delegate && (!io.WantCaptureKeyboard || InputDelegate::relativeMouseMode()))
    {
        _delegate->keyUp(event);
    }
}

void InputManager::mouseMove(int x, int y)
{
    ImGuiIO& io = ImGui::GetIO();
    if (_delegate && (!io.WantCaptureMouse || _sceneMouseButtons || _delegate->mouseInputCaptured()))
    {
        _delegate->mouseMove(x, y);
    }
}

void InputManager::mouseButtonDown(int button, int x, int y)
{
    ImGuiIO& io = ImGui::GetIO();
    if (_delegate && (!io.WantCaptureMouse || InputDelegate::relativeMouseMode()))
    {
        if (button >= 0 && button < 32)
        {
            _sceneMouseButtons |= uint32_t(1) << button;
        }
        _delegate->mouseButtonDown(button, x, y);
    }
}

void InputManager::mouseButtonUp(int button, int x, int y)
{
    const uint32_t bit = button >= 0 && button < 32 ? uint32_t(1) << button : 0;
    const bool scenePress = (_sceneMouseButtons & bit) != 0;
    _sceneMouseButtons &= ~bit;
    // A UI-owned press must never become a scene click on release outside UI.
    if (_delegate && scenePress)
    {
        _delegate->mouseButtonUp(button, x, y);
    }
}

void InputManager::mouseWheel(int deltaX, int deltaY)
{
    ImGuiIO& io = ImGui::GetIO();
    if (_delegate.get() && !io.WantCaptureMouse)
    {
        auto factor = base::PlatformTools::currentPlatform() == base::Platform::macOS
                          ? 0.7f
                          : 1.0f;

        _delegate->mouseWheel(
            static_cast<int>(static_cast<float>(deltaX) * factor),
            static_cast<int>(static_cast<float>(deltaY) * factor));
    }
}

}
}
