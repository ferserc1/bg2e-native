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

#include <bg2e/ui/UISettingsWindow.hpp>
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/app/PreferencesStore.hpp>
#include <bg2e/ui/UserInterface.hpp>
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <bg2e/ui/Text.hpp>
#include <bg2e/ui/Group.hpp>
#include <bg2e/ui/Button.hpp>
#include <bg2e/ui/Numeric.hpp>
#include <bg2e/ui/Value.hpp>
#include "detail/ToolbarConfiguration.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
#include <string>

namespace bg2e::ui {

namespace {
constexpr char preferencesContext[] = "app";
constexpr char skinKey[] = "skin";
constexpr char outlineThicknessKey[] = "selectionOutlineThickness";
constexpr char outlineColorKey[] = "selectionOutlineColor";
constexpr int defaultOutlineThickness = 1;
constexpr int maxOutlineThickness = 8;
constexpr glm::vec4 defaultOutlineColor{1.0f, 0.65f, 0.15f, 1.0f};
constexpr char backgroundLimitEnabledKey[] = "backgroundFrameRateLimitEnabled";
constexpr char backgroundMaxFrameRateKey[] = "backgroundMaxFrameRate";
constexpr char foregroundSceneFrameRateKey[] = "foregroundSceneMaxFrameRate";
constexpr char backgroundSceneFrameRateKey[] = "backgroundSceneMaxFrameRate";
}

void UISettingsWindow::init(bool showBackgroundFrameRateSettings, bool sceneFrameRateSettings)
{
    _showBackgroundFrameRateSettings = showBackgroundFrameRateSettings;
    _sceneFrameRateSettings = sceneFrameRateSettings;
    setTitle("UI Settings");
    // Leave room for toolbar preferences as well as the existing optional
    // performance sections. Normal Window scrolling remains available.
    setSize(400, (_showBackgroundFrameRateSettings || _sceneFrameRateSettings) ? 550 : 450);
    close();

    if (_sceneFrameRateSettings)
    {
        if (auto* mainLoop = app::MainLoop::current())
        {
            auto& preferences = app::PreferencesStore::instance().preferences(preferencesContext);
            constexpr auto foregroundDefault = app::MainLoop::defaultForegroundSceneMaxFrameRate;
            constexpr auto backgroundDefault = app::MainLoop::defaultBackgroundSceneMaxFrameRate;
            const auto foreground = preferences.get(foregroundSceneFrameRateKey, foregroundDefault);
            const auto background = preferences.get(backgroundSceneFrameRateKey, backgroundDefault);
            mainLoop->setSceneFrameRateLimits(
                std::isfinite(foreground) && foreground >= 0.0 ? foreground : foregroundDefault,
                std::isfinite(background) && background >= 0.0 ? background : backgroundDefault);
        }
    }
    else if (_showBackgroundFrameRateSettings)
    {
        if (auto* mainLoop = app::MainLoop::current())
        {
            auto& preferences = app::PreferencesStore::instance().preferences(preferencesContext);
            const auto storedFrameRate = preferences.get(
                backgroundMaxFrameRateKey,
                mainLoop->backgroundMaxFrameRate());
            if (std::isfinite(storedFrameRate) && storedFrameRate > 0.0)
            {
                mainLoop->setBackgroundMaxFrameRate(storedFrameRate);
            }
            mainLoop->setBackgroundFrameRateLimitEnabled(preferences.get(
                backgroundLimitEnabledKey,
                mainLoop->backgroundFrameRateLimitEnabled()));
        }
    }

    setDrawFunction([this]()
                    {
                        drawUI();
                    });
}

void UISettingsWindow::enableSkinSelection(UserInterface& session, app::Preferences& preferences)
{
    _skinSession = &session;
    _skinPreferences = &preferences;
    _lightSkin = preferences.get(skinKey, std::string("dark")) == "light";
    applySkinSelection();
}

void UISettingsWindow::enableSelectionOutlineSettings(app::Preferences& preferences,
    std::function<void(int, const glm::vec4&)> onChanged)
{
    _outlinePreferences = &preferences;
    _outlineChanged = std::move(onChanged);
    _outlineThickness = std::clamp(preferences.get(outlineThicknessKey, defaultOutlineThickness),
        defaultOutlineThickness, maxOutlineThickness);
    _outlineColor = preferences.get(outlineColorKey, defaultOutlineColor);
    for (glm::length_t channel = 0; channel < _outlineColor.length(); ++channel)
    {
        if (!std::isfinite(_outlineColor[channel]) || _outlineColor[channel] < 0.0f || _outlineColor[channel] > 1.0f)
        {
            _outlineColor = defaultOutlineColor;
            break;
        }
    }
    if (_outlineChanged)
    {
        _outlineChanged(_outlineThickness, _outlineColor);
    }
}

void UISettingsWindow::saveSelectionOutlineSettings()
{
    _outlinePreferences->set(outlineThicknessKey, _outlineThickness);
    _outlinePreferences->set(outlineColorKey, _outlineColor);
    _outlinePreferences->save();
    if (_outlineChanged)
    {
        _outlineChanged(_outlineThickness, _outlineColor);
    }
}

void UISettingsWindow::drawSelectionOutlineSection()
{
    Text::separator("Selection Outline");
    bool changed = Numeric::sliderInt("Thickness##SelectionOutline", &_outlineThickness,
        defaultOutlineThickness, maxOutlineThickness);
    Text::tooltip("Thickness in output pixels.");
    _outlineThickness = std::clamp(_outlineThickness, defaultOutlineThickness, maxOutlineThickness);

    base::Color color(_outlineColor.r, _outlineColor.g, _outlineColor.b, _outlineColor.a);
    if (Value::colorPicker("Color##SelectionOutline", color))
    {
        _outlineColor = {color.r, color.g, color.b, color.a};
        changed = true;
    }
    if (changed)
    {
        saveSelectionOutlineSettings();
    }
}

void UISettingsWindow::applySkinSelection()
{
    if (_lightSkin)
    {
        _skinSession->setSkin(skins::Light{});
    }
    else
    {
        _skinSession->setSkin(skins::Dark{});
    }
}

void UISettingsWindow::saveSkinSelection()
{
    applySkinSelection();
    _skinPreferences->set(skinKey, _lightSkin ? "light" : "dark");
    _skinPreferences->save();
}

void UISettingsWindow::drawSkinSelector()
{
    static const std::vector<std::string> skins = {"Dark", "Light"};
    uint32_t selection = _lightSkin ? 1u : 0u;
    if (Value::comboBox("Skin", skins, selection))
    {
        _lightSkin = selection == 1u;
        saveSkinSelection();
    }
}

void UISettingsWindow::drawUI()
{
    auto* mainLoop = app::MainLoop::current();
    if (Button::button("Load defaults"))
    {
        UserInterface::restoreAppearanceDefaults();
        if (_outlinePreferences)
        {
            _outlineThickness = defaultOutlineThickness;
            _outlineColor = defaultOutlineColor;
            saveSelectionOutlineSettings();
        }
        if (_skinSession)
        {
            _lightSkin = false;
            saveSkinSelection();
        }
        if (mainLoop)
        {
            mainLoop->restoreWindowTitleDefaults();
            if (_sceneFrameRateSettings || _showBackgroundFrameRateSettings)
            {
                mainLoop->restoreFrameRateDefaults(_sceneFrameRateSettings);
                auto& preferences = app::PreferencesStore::instance().preferences(preferencesContext);
                if (_sceneFrameRateSettings)
                {
                    preferences.set(foregroundSceneFrameRateKey, mainLoop->foregroundSceneMaxFrameRate());
                    preferences.set(backgroundSceneFrameRateKey, mainLoop->backgroundSceneMaxFrameRate());
                }
                else
                {
                    preferences.set(backgroundLimitEnabledKey, mainLoop->backgroundFrameRateLimitEnabled());
                    preferences.set(backgroundMaxFrameRateKey, mainLoop->backgroundMaxFrameRate());
                }
                preferences.save();
            }
        }
    }

    if (mainLoop)
    {
        bool showSceneFps = mainLoop->showSceneFpsInWindowTitle();
        if (Button::checkBox("Show scene FPS in window title", &showSceneFps))
        {
            mainLoop->setShowSceneFpsInWindowTitle(showSceneFps);
        }
    }

    float scale = UserInterface::getScale();
    if (Numeric::sliderFloat("Interface Scale", &scale, 1.0f, 2.0f))
    {
        UserInterface::setScale(scale);
    }

    if (_skinSession)
    {
        drawSkinSelector();
    }

    if (_showToolbarSettings)
    {
        drawToolbarSection();
    }

    if (_sceneFrameRateSettings)
    {
        drawSceneFrameRateSection();
    }
    else if (_showBackgroundFrameRateSettings)
    {
        drawBackgroundFrameRateSection();
    }

    if (_outlinePreferences)
    {
        drawSelectionOutlineSection();
    }

    Text::separator("Gizmos");

    using GizmoType = bg2e::manipulation::GizmoType;
    using GizmoComponent = bg2e::manipulation::GizmoComponent;

    struct GizmoTypeEntry {
        const char* label;
        GizmoType type;
    };
    static const GizmoTypeEntry types[] = {
        {"Camera", GizmoType::Camera},
        {"Point Light", GizmoType::PointLight},
        {"Spot Light", GizmoType::SpotLight},
        {"Directional Light", GizmoType::DirectionalLight},
        {"Sun Light", GizmoType::SunLight},
        {"Environment", GizmoType::Environment},
        {"Environment Capture", GizmoType::EnvironmentCapture},
        {"Drawable Instance", GizmoType::DrawableInstance},
    };

    for (auto& entry : types)
    {
        if (Group::collapsingHeader(entry.label))
        {
            bool visible = GizmoComponent::isGizmoVisible(entry.type);
            if (Button::checkBox(std::string("Visible##") + entry.label, &visible))
            {
                GizmoComponent::setGizmoVisible(entry.type, visible);
            }

            float opacity = GizmoComponent::gizmoOpacity(entry.type);
            if (Numeric::sliderFloat(std::string("Opacity##") + entry.label, &opacity, 0.0f, 1.0f))
            {
                GizmoComponent::setGizmoOpacity(entry.type, opacity);
            }

            float gizmoScale = GizmoComponent::gizmoScale(entry.type);
            if (Numeric::sliderFloat(std::string("Scale##") + entry.label, &gizmoScale, 0.01f, 0.5f))
            {
                GizmoComponent::setGizmoScale(entry.type, gizmoScale);
            }
        }
    }

    // Transform gizmo. Unlike the type gizmos above it is an independent facet,
    // with extra toggles to hide the scale handles (uniform / per-axis).
    if (Group::collapsingHeader("Transform"))
    {
        bool visible = GizmoComponent::isGizmoVisible(GizmoType::Transform);
        if (Button::checkBox("Visible##Transform", &visible))
        {
            GizmoComponent::setGizmoVisible(GizmoType::Transform, visible);
        }

        // No opacity control: the transform gizmo uses the opaque, depth-tested
        // pipeline (no blending), so opacity would have no visual effect.

        float gizmoScale = GizmoComponent::gizmoScale(GizmoType::Transform);
        if (Numeric::sliderFloat("Scale##Transform", &gizmoScale, 0.01f, 0.5f))
        {
            GizmoComponent::setGizmoScale(GizmoType::Transform, gizmoScale);
        }

        bool uniformScale = GizmoComponent::isScaleUniformVisible();
        if (Button::checkBox("Uniform scale control##Transform", &uniformScale))
        {
            GizmoComponent::setScaleUniformVisible(uniformScale);
        }

        bool axisScale = GizmoComponent::isScaleAxisVisible();
        if (Button::checkBox("Axis scale controls##Transform", &axisScale))
        {
            GizmoComponent::setScaleAxisVisible(axisScale);
        }
    }
}

void UISettingsWindow::drawToolbarSection()
{
    Text::separator("Toolbar");
    auto configuration = UserInterface::getToolbarConfiguration();
    if (detail::editToolbarConfiguration(configuration))
    {
        UserInterface::setToolbarConfiguration(configuration);
    }
}

bool detail::editToolbarConfiguration(ToolbarConfiguration& configuration)
{
    static const std::vector<std::string> presentations = {
        "Text", "Icons with tooltips", "Icons and text"
    };
    auto presentation = static_cast<uint32_t>(configuration.presentation);
    const bool presentationChanged = Value::comboBox("Presentation", presentations, presentation);
    configuration.presentation = static_cast<ToolbarPresentation>(presentation);

    const bool sizeChanged = Numeric::sliderFloat("Icon Size", &configuration.iconSize,
        minimumToolbarIconSize, maximumToolbarIconSize);
    Text::tooltip("Logical icon size before interface scaling.");
    if (sizeChanged)
    {
        // Temporary slider text input can exceed its drag bounds or be invalid.
        configuration.iconSize = std::isfinite(configuration.iconSize)
            ? std::clamp(configuration.iconSize, minimumToolbarIconSize, maximumToolbarIconSize)
            : ToolbarConfiguration{}.iconSize;
    }
    return presentationChanged || sizeChanged;
}

void UISettingsWindow::drawBackgroundFrameRateSection()
{
    auto* mainLoop = app::MainLoop::current();
    if (!mainLoop)
    {
        return;
    }

    Text::separator("Background Performance");

    auto& preferences = app::PreferencesStore::instance().preferences(preferencesContext);

    bool enabled = mainLoop->backgroundFrameRateLimitEnabled();
    if (Button::checkBox("Limit frame rate when unfocused", &enabled))
    {
        mainLoop->setBackgroundFrameRateLimitEnabled(enabled);
        preferences.set(backgroundLimitEnabledKey, enabled);
    }

    float maxFrameRate = static_cast<float>(mainLoop->backgroundMaxFrameRate());
    if (Numeric::drag("Maximum background FPS", &maxFrameRate, 0.1f, 0.1f, 240.0f))
    {
        mainLoop->setBackgroundMaxFrameRate(static_cast<double>(maxFrameRate));
        preferences.set(backgroundMaxFrameRateKey, static_cast<double>(maxFrameRate));
    }
}

void UISettingsWindow::drawSceneFrameRateSection()
{
    auto* mainLoop = app::MainLoop::current();
    if (!mainLoop)
    {
        return;
    }
    Text::separator("Scene Performance");
    Text::text("0 = unlimited. UI always runs at presentation speed.");
    float foreground = static_cast<float>(mainLoop->foregroundSceneMaxFrameRate());
    float background = static_cast<float>(mainLoop->backgroundSceneMaxFrameRate());
    bool changed = Numeric::drag("Maximum foreground scene FPS", &foreground, 1.0f, 0.0f, 1000.0f);
    changed = Numeric::drag("Maximum background scene FPS", &background, 0.1f, 0.0f, 1000.0f) || changed;
    if (changed && std::isfinite(foreground) && foreground >= 0.0f &&
        std::isfinite(background) && background >= 0.0f)
    {
        mainLoop->setSceneFrameRateLimits(foreground, background);
        auto& preferences = app::PreferencesStore::instance().preferences(preferencesContext);
        preferences.set(foregroundSceneFrameRateKey, static_cast<double>(foreground));
        preferences.set(backgroundSceneFrameRateKey, static_cast<double>(background));
        preferences.save();
    }
}

}
