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

#include <bg2e/ui/Window.hpp>

namespace bg2e::app { class Preferences; }

namespace bg2e {
namespace ui {

class UserInterface;

class BG2E_API UISettingsWindow : public Window {
  public:
    void init(bool showBackgroundFrameRateSettings = false, bool sceneFrameRateSettings = false);

    // Load and show the Dark/Light preference. Both objects must outlive
    // use of the selector. Missing or invalid values select Dark.
    void enableSkinSelection(UserInterface& session, app::Preferences& preferences);

    void setToolbarSettingsVisible(bool visible)
    {
        _showToolbarSettings = visible;
    }

  private:
    void drawUI();
    void drawSkinSelector();
    void drawToolbarSection();
    void drawBackgroundFrameRateSection();
    void drawSceneFrameRateSection();

    void applySkinSelection();
    void saveSkinSelection();

    UserInterface* _skinSession = nullptr;
    app::Preferences* _skinPreferences = nullptr;
    bool _lightSkin = false;
    bool _showBackgroundFrameRateSettings = false;
    bool _sceneFrameRateSettings = false;
    bool _showToolbarSettings = true;
};

}
}
