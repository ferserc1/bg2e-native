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

#include <bg2e/ui/SnappingWidget.hpp>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <locale>
#include <sstream>
#include <utility>

namespace bg2e::ui {

namespace {

struct StepPreset {
    const char* label;
    double value;
};

constexpr StepPreset stepPresets[] = {
    {"0.001", 0.001}, {"0.01", 0.01}, {"0.1", 0.1}, {"1", 1.0}, {"10", 10.0}
};

bool matchesStep(double step, double reference)
{
    // Stored JSON numbers may have passed through single precision.
    return std::abs(step - reference) <= std::numeric_limits<float>::epsilon() * reference;
}

}

bool SnappingWidget::draw(math::LinearSnapSettings& settings)
{
    ImGui::PushID(this);
    bool changed = ImGui::Checkbox("Snap", &settings.enabled);
    if (!settings.enabled)
    {
        _editingStep = false;
        _focusStep = false;
        ImGui::PopID();
        return changed;
    }

    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Step");
    ImGui::SameLine();

    const auto matchingPreset = std::ranges::find_if(stepPresets, [&settings](const auto& candidate)
    {
        return matchesStep(settings.step, candidate.value);
    });
    const double defaultStep = math::LinearSnapSettings{}.step;
    const double displayStep = matchesStep(settings.step, defaultStep) ? defaultStep : settings.step;
    const std::string preview = matchingPreset == std::end(stepPresets)
        ? std::format("{}", displayStep) : matchingPreset->label;
    const float width = std::max(ImGui::CalcTextSize(preview.c_str()).x, ImGui::CalcTextSize("0.001").x)
        + 2.0f * ImGui::GetStyle().FramePadding.x;
    if (_editingStep)
    {
        // ImGui applies the focus request on the next frame.
        const bool requestingFocus = std::exchange(_focusStep, false);
        if (requestingFocus)
        {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(width);
        if (ImGui::InputText("##Step value", _stepText.data(), _stepText.size(),
            ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue |
                ImGuiInputTextFlags_CharsScientific))
        {
            auto candidate = settings;
            std::istringstream stream(_stepText.data());
            stream.imbue(std::locale::classic());
            if (stream >> candidate.step && stream.eof() && candidate.valid() && candidate.step != settings.step)
            {
                settings = candidate;
                changed = true;
            }
            _editingStep = false;
        }
        else if (!requestingFocus && !ImGui::IsItemActive())
        {
            _editingStep = false;
        }
    }
    else
    {
        const bool pressed = ImGui::Button((preview + "###Step preview").c_str(), ImVec2(width, 0.0f));
        if ((ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) ||
            (pressed && !ImGui::IsItemHovered()))
        {
            std::copy_n(preview.c_str(), preview.size() + 1, _stepText.begin());
            _editingStep = true;
            _focusStep = true;
        }
        ImGui::SetItemTooltip("Double-click to enter a custom step");
    }

    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
    constexpr auto presetsPopup = "Step presets";
    if (ImGui::ArrowButton("##Open step presets", ImGuiDir_Down))
    {
        ImGui::OpenPopup(presetsPopup);
    }
    ImGui::SetItemTooltip("Choose a preset step");
    if (ImGui::IsPopupOpen(presetsPopup))
    {
        // Keep the list below the arrow and inside the right edge of the viewport.
        const auto arrowEnd = ImGui::GetItemRectMax();
        ImGui::SetNextWindowPos(arrowEnd, ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    }
    if (ImGui::BeginPopup(presetsPopup, ImGuiWindowFlags_NoMove))
    {
        for (const auto& preset : stepPresets)
        {
            const bool selected = matchesStep(settings.step, preset.value);
            if (ImGui::Selectable(preset.label, selected))
            {
                changed |= settings.step != preset.value;
                settings.step = preset.value;
                _editingStep = false;
                _focusStep = false;
            }
            if (selected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndPopup();
    }

    ImGui::SameLine();
    bool absolute = settings.mode == math::LinearSnapMode::Absolute;
    if (ImGui::Checkbox("Absolute", &absolute))
    {
        settings.mode = absolute ? math::LinearSnapMode::Absolute : math::LinearSnapMode::Relative;
        changed = true;
    }
    ImGui::SetItemTooltip("Align linear snapping to the world axes");

    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Angle");
    ImGui::SameLine();
    const auto anglePreview = std::format("{}°", settings.angleStepDegrees);
    if (ImGui::BeginCombo("##Angle step", anglePreview.c_str(),
        ImGuiComboFlags_WidthFitPreview | ImGuiComboFlags_PopupAlignLeft))
    {
        for (const double step : {90.0, 45.0, 22.5, 11.25})
        {
            const bool selected = settings.angleStepDegrees == step;
            const auto label = std::format("{}°", step);
            if (ImGui::Selectable(label.c_str(), selected))
            {
                settings.angleStepDegrees = step;
                changed |= !selected;
            }
            if (selected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    ImGui::PopID();
    return changed;
}

}
