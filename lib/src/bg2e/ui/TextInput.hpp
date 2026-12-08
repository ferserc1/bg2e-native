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

#include <imgui.h>

#include <string>

namespace bg2e::ui::detail {

inline bool editString(const char* label, std::string& value, const char* hint = nullptr,
    float multilineHeight = 0.0f)
{
    const auto resize = [](ImGuiInputTextCallbackData* edit)
    {
        auto& text = *static_cast<std::string*>(edit->UserData);
        text.resize(edit->BufTextLen);
        edit->Buf = text.data();
        return 0;
    };
    if (multilineHeight > 0.0f)
    {
        return ImGui::InputTextMultiline(label, value.data(), value.capacity() + 1,
            ImVec2(0.0f, multilineHeight), ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_AllowTabInput,
            resize, &value);
    }
    if (hint)
    {
        return ImGui::InputTextWithHint(label, hint, value.data(), value.capacity() + 1,
            ImGuiInputTextFlags_CallbackResize, resize, &value);
    }
    return ImGui::InputText(label, value.data(), value.capacity() + 1,
        ImGuiInputTextFlags_CallbackResize, resize, &value);
}

}
