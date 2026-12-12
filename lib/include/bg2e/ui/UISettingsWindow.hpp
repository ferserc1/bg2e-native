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
#include <bg2e/math/glm.hpp>
#include <functional>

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

    // Load and publish the stored values, then show the selection outline controls.
    // Preferences must outlive the selector.
    void enableSelectionOutlineSettings(app::Preferences& preferences,
        std::function<void(int thickness, const glm::vec4& color)> onChanged);

    void enableColliderSettings(app::Preferences& preferences,
        std::function<void(int thickness, const glm::vec4& color)> onChanged);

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

    struct OutlineSettings {
        const char* title;
        const char* id;
        const char* thicknessKey;
        const char* colorKey;
        glm::vec4 defaultColor;
        app::Preferences* preferences = nullptr;
        std::function<void(int, const glm::vec4&)> changed{};
        int thickness = 1;
        glm::vec4 color{1};

        void load(app::Preferences& store, std::function<void(int, const glm::vec4&)> callback);
        void save();
        void reset();
        void draw();
    };

    UserInterface* _skinSession = nullptr;
    app::Preferences* _skinPreferences = nullptr;
    OutlineSettings _selection{"Selection Outline", "SelectionOutline", "selectionOutlineThickness",
        "selectionOutlineColor", {1.0f, 0.65f, 0.15f, 1.0f}};
    OutlineSettings _colliders{"Collider Outlines", "ColliderOutline", "colliderThickness",
        "colliderColor", {0, 1, 1, 1}};
    bool _lightSkin = false;
    bool _showBackgroundFrameRateSettings = false;
    bool _sceneFrameRateSettings = false;
    bool _showToolbarSettings = true;
};

}
}
