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

#include <cmath>
#include <stdexcept>
#include <unordered_set>

namespace bg2e::ui {
namespace {
using json::JsonNode;
using NodePtr = std::shared_ptr<JsonNode>;
constexpr std::size_t maxDepth = 128;

NodePtr copyValue(const JsonNode* source, std::size_t depth, std::unordered_set<const JsonNode*>& ancestors)
{
    if (depth > maxDepth)
    {
        throw std::invalid_argument("JSON values may be nested up to 128 levels");
    }
    if (!source || source->isNull())
    {
        return std::make_shared<JsonNode>();
    }
    if (!ancestors.insert(source).second)
    {
        throw std::invalid_argument("JSON values cannot contain cycles");
    }

    NodePtr result;
    if (source->isObject())
    {
        json::JsonObject members;
        for (const auto& [key, value] : source->objectValue())
        {
            members.emplace(key, copyValue(value.get(), depth + 1, ancestors));
        }
        result = json::JSON(std::move(members));
    }
    else if (source->isList())
    {
        json::JsonList elements;
        elements.reserve(source->listValue().size());
        for (const auto& value : source->listValue())
        {
            elements.push_back(copyValue(value.get(), depth + 1, ancestors));
        }
        result = json::JSON(std::move(elements));
    }
    else if (source->isNumber())
    {
        // JsonNode exposes its number getter on mutable values only.
        auto scalar = *source;
        const auto number = scalar.numberValue();
        if (!std::isfinite(number))
        {
            throw std::invalid_argument("JSON numbers must be finite");
        }
        result = json::JSON(number);
    }
    else if (source->isBool())
    {
        result = json::JSON(source->boolValue());
    }
    else
    {
        result = json::JSON(source->stringValue());
    }
    ancestors.erase(source);
    return result;
}

NodePtr copyValue(const JsonNode* source, std::size_t depth = 0)
{
    std::unordered_set<const JsonNode*> ancestors;
    return copyValue(source, depth, ancestors);
}

NodePtr newArrayElement(const json::JsonList& list)
{
    if (list.empty())
    {
        return json::JSON("");
    }
    const auto& last = *list.back();
    if (last.isObject())
    {
        return json::JSON(json::JsonObject{});
    }
    if (last.isList())
    {
        return json::JSON(json::JsonList{});
    }
    if (last.isNumber())
    {
        return json::JSON(0.0f);
    }
    if (last.isBool())
    {
        return json::JSON(false);
    }
    if (last.isNull())
    {
        return std::make_shared<JsonNode>();
    }
    return json::JSON("");
}

}

JsonValueDraft::JsonValueDraft(const std::shared_ptr<const JsonNode>& value) : _root(copyValue(value.get()))
{
}

std::shared_ptr<JsonNode> JsonValueDraft::value() const
{
    return copyValue(_root.get());
}

std::shared_ptr<JsonNode>* JsonValueDraft::slot(std::span<const Path::value_type> path)
{
    auto* entry = &_root;
    for (const auto& part : path)
    {
        if (const auto* key = std::get_if<std::string>(&part))
        {
            if (!(*entry)->isObject())
            {
                return nullptr;
            }
            auto& object = (*entry)->objectValue();
            const auto member = object.find(*key);
            if (member == object.end())
            {
                return nullptr;
            }
            entry = &member->second;
        }
        else
        {
            const auto index = std::get<std::size_t>(part);
            if (!(*entry)->isList() || index >= (*entry)->listValue().size())
            {
                return nullptr;
            }
            entry = &(*entry)->listValue()[index];
        }
    }
    return entry;
}

bool JsonValueDraft::setValue(const Path& path, const std::shared_ptr<const JsonNode>& value)
{
    if (auto* entry = slot(path))
    {
        *entry = copyValue(value.get(), path.size());
        return true;
    }
    return false;
}

bool JsonValueDraft::insertMember(const Path& path, const std::string& key)
{
    const auto* entry = slot(path);
    if (!entry || !(*entry)->isObject() || path.size() >= maxDepth)
    {
        return false;
    }
    auto& object = (*entry)->objectValue();
    if (object.contains(key))
    {
        return false;
    }
    return object.emplace(key, json::JSON("")).second;
}

bool JsonValueDraft::renameMember(const Path& path, const std::string& from, const std::string& to)
{
    const auto* entry = slot(path);
    if (!entry || !(*entry)->isObject())
    {
        return false;
    }
    auto& object = (*entry)->objectValue();
    const auto existing = object.find(from);
    if (existing == object.end())
    {
        return false;
    }
    if (from == to)
    {
        return true;
    }
    if (object.contains(to))
    {
        return false;
    }
    auto destination = to;
    auto member = object.extract(existing);
    member.key().swap(destination);
    object.insert(std::move(member));
    return true;
}

bool JsonValueDraft::insertElement(const Path& path, std::size_t index)
{
    auto* entry = slot(path);
    if (!entry || !(*entry)->isList() || path.size() >= maxDepth)
    {
        return false;
    }
    auto& list = (*entry)->listValue();
    if (index > list.size())
    {
        return false;
    }
    list.insert(list.begin() + index, newArrayElement(list));
    return true;
}

bool JsonValueDraft::remove(const Path& path)
{
    if (path.empty())
    {
        return false;
    }
    const auto* entry = slot(std::span(path).first(path.size() - 1));
    if (!entry)
    {
        return false;
    }
    if (const auto* key = std::get_if<std::string>(&path.back()))
    {
        return (*entry)->isObject() && (*entry)->objectValue().erase(*key) != 0;
    }
    const auto index = std::get<std::size_t>(path.back());
    if (!(*entry)->isList() || index >= (*entry)->listValue().size())
    {
        return false;
    }
    auto& list = (*entry)->listValue();
    list.erase(list.begin() + index);
    return true;
}

}
