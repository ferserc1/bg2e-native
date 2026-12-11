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

#include <bg2e/ui/IconCaptureWidget.hpp>

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace bg2e::ui {

struct IconCaptureWidget::Impl {
    int size = 3;
    int frames = 8;
    bool bestView = true;
    bool flatBackground = false;
    float background[3]{0.08f, 0.08f, 0.08f};
    bool selecting = false;
    std::optional<ImVec2> anchor;
};

IconCaptureWidget::IconCaptureWidget() : _impl(std::make_unique<Impl>())
{
}

IconCaptureWidget::~IconCaptureWidget() = default;

uint32_t IconCaptureWidget::drawSizeSelector()
{
    const char* labels[] = {"32 px", "48 px", "64 px", "128 px", "256 px"};
    constexpr uint32_t sizes[] = {32, 48, 64, 128, 256};
    ImGui::PushID(this);
    ImGui::Combo("Size", &_impl->size, labels, IM_ARRAYSIZE(labels));
    ImGui::PopID();
    return sizes[_impl->size];
}

IconRenderOptions IconCaptureWidget::drawRenderOptions(bool allowBestView, bool allowFlatBackground)
{
    ImGui::PushID(this);
    ImGui::SliderInt("Frames to accumulate", &_impl->frames, 1, 64);
    if (allowBestView)
    {
        ImGui::Checkbox("Analyze best view", &_impl->bestView);
    }
    std::optional<glm::vec4> color;
    if (allowFlatBackground)
    {
        ImGui::Checkbox("Flat background", &_impl->flatBackground);
        if (_impl->flatBackground)
        {
            ImGui::ColorEdit3("Background", _impl->background);
            color.emplace(_impl->background[0], _impl->background[1], _impl->background[2], 1.f);
        }
    }
    ImGui::PopID();
    return {uint32_t(_impl->frames), allowBestView && _impl->bestView, color};
}

void IconCaptureWidget::beginRegion()
{
    _impl->selecting = true;
    _impl->anchor.reset();
}

bool IconCaptureWidget::selectingRegion() const
{
    return _impl->selecting;
}

void IconCaptureWidget::cancelRegion()
{
    _impl->selecting = false;
    _impl->anchor.reset();
}

std::optional<glm::vec4> IconCaptureWidget::drawRegion(float left, float top, float right, float bottom)
{
    if (!_impl->selecting)
    {
        return std::nullopt;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || right <= left || bottom <= top)
    {
        cancelRegion();
        return std::nullopt;
    }
    const auto* viewport = ImGui::GetMainViewport();
    const ImVec2 origin = viewport->Pos;
    const ImVec2 minimum{origin.x + left, origin.y + top};
    const ImVec2 maximum{origin.x + right, origin.y + bottom};
    const auto mouse = ImGui::GetMousePos();
    ImGui::SetNextWindowPos(minimum);
    ImGui::SetNextWindowSize({right - left, bottom - top});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushID(this);
    const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav;
    const auto id = std::string("##icon-region-") + std::to_string(ImGui::GetID("region"));
    ImGui::Begin(id.c_str(), nullptr, flags);
    ImGui::InvisibleButton("Region", {right - left, bottom - top});
    if (ImGui::IsItemActivated())
    {
        _impl->anchor = mouse;
    }
    std::optional<glm::vec4> region;
    if (_impl->anchor)
    {
        const ImVec2 anchor{std::clamp(_impl->anchor->x, minimum.x, maximum.x),
            std::clamp(_impl->anchor->y, minimum.y, maximum.y)};
        const float dx = std::clamp(mouse.x, minimum.x, maximum.x) - anchor.x;
        const float dy = std::clamp(mouse.y, minimum.y, maximum.y) - anchor.y;
        const float side = std::min({std::max(std::abs(dx), std::abs(dy)),
            dx < 0.f ? anchor.x - minimum.x : maximum.x - anchor.x,
            dy < 0.f ? anchor.y - minimum.y : maximum.y - anchor.y});
        const ImVec2 start{anchor.x - (dx < 0.f ? side : 0.f), anchor.y - (dy < 0.f ? side : 0.f)};
        ImGui::GetWindowDrawList()->AddRect(start, {start.x + side, start.y + side}, IM_COL32(255, 255, 255, 255));
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        {
            _impl->anchor.reset();
            if (side >= 1.f)
            {
                region = glm::vec4((start.x - origin.x) / viewport->Size.x,
                    (start.y - origin.y) / viewport->Size.y, side / viewport->Size.x, side / viewport->Size.y);
            }
        }
    }
    ImGui::End();
    ImGui::PopID();
    ImGui::PopStyleVar();
    if (region)
    {
        cancelRegion();
    }
    return region;
}

}
