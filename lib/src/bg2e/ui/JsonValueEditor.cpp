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

#include <bg2e/ui/JsonValueEditor.hpp>
#include <bg2e/ui/ModalDialog.hpp>
#include <bg2e/ui/UserInterface.hpp>

#include "../json/StrictJsonParser.hpp"
#include "TextInput.hpp"

#include <imgui.h>

#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace bg2e::ui {
namespace {
using json::JsonNode;
using JsonPath = JsonValueDraft::Path;

enum ValueType
{
    Null, String, Number, Boolean, Array, Object
};

constexpr const char* typeNames[] = {"Null", "String", "Number", "Boolean", "Array", "Object"};

ValueType valueType(const JsonNode& value)
{
    if (value.isString())
    {
        return String;
    }
    if (value.isNumber())
    {
        return Number;
    }
    if (value.isBool())
    {
        return Boolean;
    }
    if (value.isList())
    {
        return Array;
    }
    if (value.isObject())
    {
        return Object;
    }
    return Null;
}

std::shared_ptr<JsonNode> defaultValue(ValueType type)
{
    switch (type)
    {
    case String:
        return json::JSON("");
    case Number:
        return json::JSON(0.0f);
    case Boolean:
        return json::JSON(false);
    case Array:
        return json::JSON(json::JsonList{});
    case Object:
        return json::JSON(json::JsonObject{});
    case Null:
        return std::make_shared<JsonNode>();
    }
    throw std::logic_error("Unknown JSON value type");
}

}

struct JsonValueEditor::Impl {
    struct InvalidText {
        std::string text;
        std::string error;
        std::weak_ptr<JsonNode> owner;
    };

    ModalDialog dialog;
    std::optional<JsonValueDraft> draft;
    Submit submit;
    std::string error;
    std::unordered_map<ImGuiID, InvalidText> invalid;

    template <typename Apply>
    void input(const char* label, std::string text, const std::shared_ptr<JsonNode>& owner, Apply apply)
    {
        const auto id = ImGui::GetID(label);
        if (const auto pending = invalid.find(id); pending != invalid.end())
        {
            if (pending->second.owner.lock() == owner)
            {
                text = pending->second.text;
            }
            else
            {
                invalid.erase(pending);
            }
        }
        if (detail::editString(label, text))
        {
            auto message = apply(text);
            if (message.empty())
            {
                invalid.erase(id);
            }
            else
            {
                invalid.insert_or_assign(id, InvalidText{std::move(text), std::move(message), owner});
            }
        }
        if (const auto pending = invalid.find(id); pending != invalid.end())
        {
            ImGui::TextWrapped("%s", pending->second.error.c_str());
        }
    }

    void drawObject(JsonNode& value, JsonPath& path)
    {
        auto& members = value.objectValue();
        std::vector<std::string> keys;
        keys.reserve(members.size());
        for (const auto& member : members)
        {
            keys.push_back(member.first);
        }
        for (auto& key : keys)
        {
            auto member = members.at(key);
            ImGui::PushID(member.get());
            const bool remove = ImGui::SmallButton("Remove");
            if (!remove)
            {
                ImGui::SameLine();
                input("Key", key, member, [&](const std::string& newKey) -> std::string
                {
                    if (!draft->renameMember(path, key, newKey))
                    {
                        return "This object already has a member with that key.";
                    }
                    key = newKey;
                    return {};
                });
            }
            path.emplace_back(key);
            if (remove)
            {
                draft->remove(path);
            }
            else
            {
                ImGui::Indent();
                drawValue(path, member);
                ImGui::Unindent();
            }
            path.pop_back();
            ImGui::PopID();
        }
        if (ImGui::SmallButton("Add member"))
        {
            std::string key = "key";
            for (std::size_t suffix = 2; members.contains(key); ++suffix)
            {
                key = "key" + std::to_string(suffix);
            }
            if (!draft->insertMember(path, key))
            {
                error = "JSON values may be nested up to 128 levels.";
            }
        }
    }

    void drawArray(JsonNode& value, JsonPath& path)
    {
        auto& elements = value.listValue();
        for (std::size_t index = 0; index < elements.size();)
        {
            auto element = elements[index];
            ImGui::PushID(element.get());
            const bool remove = ImGui::SmallButton("Remove");
            if (remove)
            {
                path.emplace_back(index);
                draft->remove(path);
                path.pop_back();
            }
            else
            {
                ImGui::SameLine();
                const auto position = index + 1;
                if (ImGui::SmallButton("Insert before"))
                {
                    if (draft->insertElement(path, index))
                    {
                        ++index;
                    }
                    else
                    {
                        error = "JSON values may be nested up to 128 levels.";
                    }
                }
                ImGui::SameLine();
                ImGui::Text("Element %zu", position);
                ImGui::Indent();
                path.emplace_back(index);
                drawValue(path, element);
                path.pop_back();
                ImGui::Unindent();
                ++index;
            }
            ImGui::PopID();
        }
        if (ImGui::SmallButton("Add element") && !draft->insertElement(path, elements.size()))
        {
            error = "JSON values may be nested up to 128 levels.";
        }
    }

    void drawValue(JsonPath& path, const std::shared_ptr<JsonNode>& entry)
    {
        auto& value = *entry;
        ImGui::PushID(&value);
        const auto type = valueType(value);
        int selected = type;
        ImGui::SetNextItemWidth(125.0f * UserInterface::getScale());
        if (ImGui::Combo("Type", &selected, typeNames, IM_ARRAYSIZE(typeNames)))
        {
            draft->setValue(path, defaultValue(static_cast<ValueType>(selected)));
            ImGui::PopID();
            return;
        }
        if (type == Object || type == Array)
        {
            const auto flags = path.empty() ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None;
            if (ImGui::TreeNodeEx(type == Object ? "Members" : "Elements", flags))
            {
                if (type == Object)
                {
                    drawObject(value, path);
                }
                else
                {
                    drawArray(value, path);
                }
                ImGui::TreePop();
            }
        }
        else if (type == String)
        {
            auto text = value.stringValue();
            if (detail::editString("Value", text, nullptr, ImGui::GetFrameHeightWithSpacing() * 2.0f))
            {
                value.setValue(text);
            }
        }
        else if (type == Number)
        {
            input("Value", value.toString(0), entry, [&](const std::string& edited) -> std::string
            {
                try
                {
                    const auto parsed = json::detail::StrictJsonParser(edited).parse();
                    if (parsed->isNumber())
                    {
                        value.setValue(parsed->numberValue());
                        return {};
                    }
                }
                catch (const std::logic_error&)
                {
                }
                return "Enter a finite JSON number.";
            });
        }
        else if (type == Boolean)
        {
            auto selected = value.boolValue();
            if (ImGui::Checkbox("Value", &selected))
            {
                value.setValue(selected);
            }
        }
        ImGui::PopID();
    }

    void drawContent()
    {
        if (!error.empty())
        {
            ImGui::TextWrapped("%s", error.c_str());
        }
        if (ImGui::BeginChild("##json-values", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()),
                ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar))
        {
            JsonPath rootPath;
            drawValue(rootPath, draft->_root);
        }
        ImGui::EndChild();
        std::erase_if(invalid, [](const auto& entry)
        {
            return entry.second.owner.expired();
        });

        ImGui::BeginDisabled(!invalid.empty());
        const bool save = ImGui::Button("Save");
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
            dialog.close();
            return;
        }
        if (!invalid.empty())
        {
            ImGui::SameLine();
            if (ImGui::Button("Revert invalid edits"))
            {
                invalid.clear();
            }
        }
        if (save)
        {
            try
            {
                const auto callback = submit;
                callback(draft->value());
                dialog.close();
            }
            catch (const std::exception& failure)
            {
                error = *failure.what() ? failure.what() : "Could not save the JSON value.";
            }
            catch (...)
            {
                error = "Could not save the JSON value.";
            }
        }
    }

    void clearDraft()
    {
        draft.reset();
        submit = {};
        error.clear();
        invalid.clear();
    }
};

JsonValueEditor::JsonValueEditor() : _impl(std::make_unique<Impl>())
{
    _impl->dialog.setTitle("Edit JSON value");
}

JsonValueEditor::~JsonValueEditor() = default;

void JsonValueEditor::setTitle(const std::string& title)
{
    _impl->dialog.setTitle(title);
}

bool JsonValueEditor::isOpen() const
{
    return _impl->dialog.isOpen();
}

void JsonValueEditor::open(const std::shared_ptr<const JsonNode>& value, Submit submit)
{
    if (!submit)
    {
        throw std::invalid_argument("A JSON editor requires a submission callback");
    }
    if (isOpen())
    {
        throw std::logic_error("The JSON editor is already open");
    }
    _impl->draft.emplace(value);
    _impl->submit = std::move(submit);
    const auto scale = UserInterface::getScale();
    _impl->dialog.setSize(static_cast<int>(620.0f * scale), static_cast<int>(500.0f * scale));
    _impl->dialog.open();
}

void JsonValueEditor::close()
{
    _impl->dialog.close();
    _impl->clearDraft();
}

void JsonValueEditor::draw()
{
    if (isOpen())
    {
        _impl->dialog.draw([this]
        {
            _impl->drawContent();
        });
        if (!isOpen())
        {
            _impl->clearDraft();
        }
    }
}

}
