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

#include <bg2e/ui/AboutWindow.hpp>
#include <bg2e/app/MessageBox.hpp>
#include <bg2e/ui/Image.hpp>
#include <bg2e/ui/UserInterface.hpp>
#include <bg2e/version.hpp>

#include "detail/IconWidgets.hpp"

#include <SDL_misc.h>
#include <imgui.h>

#include <algorithm>
#include <string_view>
#include <utility>

namespace bg2e::ui {
namespace {

void drawCenteredText(std::string_view text, float left, float width)
{
    while (!text.empty())
    {
        const auto* begin = text.data();
        const auto* end = begin + text.size();
        const auto* paragraphEnd = std::find(begin, end, '\n');
        const auto* lineEnd = ImGui::GetFont()->CalcWordWrapPosition(
            ImGui::GetFontSize(), begin, paragraphEnd, width);
        if (lineEnd == begin)
        {
            lineEnd = paragraphEnd;
        }

        const auto textWidth = ImGui::CalcTextSize(begin, lineEnd).x;
        ImGui::SetCursorPosX(left + std::max(0.0f, (width - textWidth) / 2.0f));
        ImGui::TextUnformatted(begin, lineEnd);

        while (lineEnd < paragraphEnd && (*lineEnd == ' ' || *lineEnd == '\t'))
        {
            ++lineEnd;
        }
        if (lineEnd == paragraphEnd && paragraphEnd != end)
        {
            ++lineEnd;
        }
        text.remove_prefix(static_cast<std::size_t>(lineEnd - begin));
    }
}

}

AboutWindow::AboutWindow()
{
    setTitle("About");
    options.noMenu = true;
    options.autoResize = true;
    close();
}

void AboutWindow::setLogo(std::filesystem::path path)
{
    _logoPath = std::move(path);
}

void AboutWindow::setApplication(std::string title, std::string copyright)
{
    _applicationTitle = std::move(title);
    _copyright = std::move(copyright);
}

void AboutWindow::setVersion(std::string version)
{
    _version = std::move(version);
}

void AboutWindow::setLicense(License license)
{
    _license = std::move(license);
}

void AboutWindow::draw()
{
    if (!isOpen())
    {
        return;
    }

    constexpr float logoSize = 144.0f;
    const auto logo = detail::resolveIcon(_logoPath);
    const auto scale = UserInterface::getScale();
    const auto padding = 40.0f * scale;
    const auto width = 460.0f * scale;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padding, padding));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowTitleAlign, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowContentSize(ImVec2(width, 0.0f));
    Window::draw([&]
    {
        const auto left = ImGui::GetCursorPosX();
        const auto centered = [&](std::string_view text)
        {
            drawCenteredText(text, left, width);
        };
        const auto sectionGap = [&]
        {
            const auto spacing = ImGui::GetStyle().ItemSpacing.y;
            ImGui::Dummy(ImVec2(0.0f, std::max(0.0f, padding - spacing * 2.0f)));
        };

        if (logo && logo->valid())
        {
            ImGui::SetCursorPosX(left + (width - logoSize * scale) / 2.0f);
            Image::icon(logo, logoSize);
            sectionGap();
        }

        centered(_applicationTitle);
        if (_version.empty())
        {
            const auto formatVersion = [](Version version)
            {
                return std::to_string(version.major) + "." +
                    std::to_string(version.minor) + "." + std::to_string(version.patch);
            };
            centered("Engine " + formatVersion(getEngineVersion()) + " (" + getBuildType() + ")");
            centered("Commit " + std::string(getVersionCommit()));
            centered("SDK " + formatVersion(getSDKVersion()));
            centered("Plugin API " + formatVersion(getPluginAPIVersion()));
        }
        else
        {
            centered(_version);
        }
        centered(_copyright);

        sectionGap();
        centered(_license.title);
        centered(_license.description);
        if (_license.showLink && !_license.url.empty())
        {
            constexpr auto label = "Read the license";
            const auto buttonWidth = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
            ImGui::SetCursorPosX(left + (width - buttonWidth) / 2.0f);
            if (ImGui::Button(label) && SDL_OpenURL(_license.url.c_str()) != 0)
            {
                app::MessageBox::showError("Unable to open the license", _license.url);
            }
        }
    });
    ImGui::PopStyleVar(2);
}

}
