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

#include <bg2e/ui/JsonViewer.hpp>

#include <bg2e/json/JsonNode.hpp>
#include <bg2e/ui/TreeView.hpp>
#include <bg2e/ui/UserInterface.hpp>

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <string>
#include <vector>

namespace bg2e::ui {
namespace {

void drawValue(const json::JsonNode* value, const std::string& prefix, int expandedLevels,
    std::vector<const json::JsonNode*>& ancestors)
{
    if (!value)
    {
        ImGui::Text("%snull", prefix.c_str());
        return;
    }
    const bool object = value->isObject();
    const bool array = value->isList();
    if (!object && !array)
    {
        auto scalar = *value;
        const auto text = scalar.toString();
        ImGui::Text("%s%s", prefix.c_str(), text.c_str());
        return;
    }
    const auto count = object ? value->objectValue().size() : value->listValue().size();
    if (count == 0)
    {
        ImGui::Text("%s%s", prefix.c_str(), object ? "{}" : "[]");
        return;
    }
    if (std::ranges::find(ancestors, value) != ancestors.end())
    {
        ImGui::Text("%s[Circular reference]", prefix.c_str());
        return;
    }

    const bool defaultOpen = expandedLevels == -1 ||
        (expandedLevels > 0 && ancestors.size() < static_cast<std::size_t>(expandedLevels));
    const auto label = prefix + (object ? "Object (" : "Array (") + std::to_string(count) + ")";
    if (!TreeView::beginNode("##container", label, defaultOpen))
    {
        return;
    }

    ancestors.push_back(value);
    if (object)
    {
        int index = 0;
        for (const auto& [key, element] : value->objectValue())
        {
            ImGui::PushID(index++);
            drawValue(element.get(), json::JsonNode(key).toString() + ": ", expandedLevels, ancestors);
            ImGui::PopID();
        }
    }
    else
    {
        int index = 0;
        for (const auto& element : value->listValue())
        {
            ImGui::PushID(index);
            drawValue(element.get(), "[" + std::to_string(index) + "]: ", expandedLevels, ancestors);
            ImGui::PopID();
            ++index;
        }
    }
    ancestors.pop_back();
    TreeView::endNode();
}

}

void JsonViewer::draw(const char* id, const json::JsonNode* value, float maxHeight, int expandedLevels)
{
    std::vector<const json::JsonNode*> ancestors;
    if (maxHeight > 0.0f)
    {
        ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, maxHeight * UserInterface::getScale()));
        if (ImGui::BeginChild(id, ImVec2(0, 0),
                ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize,
                ImGuiWindowFlags_HorizontalScrollbar))
        {
            drawValue(value, {}, expandedLevels, ancestors);
        }
        ImGui::EndChild();
    }
    else
    {
        ImGui::PushID(id);
        ImGui::BeginGroup();
        drawValue(value, {}, expandedLevels, ancestors);
        ImGui::EndGroup();
        ImGui::PopID();
    }
}

}
