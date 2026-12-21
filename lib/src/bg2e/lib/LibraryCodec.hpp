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

#include <bg2e/lib/Library.hpp>

#include <stdexcept>
#include <utility>

namespace bg2e::lib::detail {

struct LibraryCodec {
    static std::unique_ptr<Node> makeNode(NodeType type)
    {
        switch (type)
        {
        case NodeType::Group:
            return std::make_unique<GroupNode>();
        case NodeType::Model:
            return std::make_unique<ModelNode>();
        case NodeType::Material:
            return std::make_unique<MaterialNode>();
        }
        throw std::invalid_argument("Unknown library node type");
    }

    // Metadata is mutable even through a const node. Never share its JSON tree between jobs.
    static std::shared_ptr<json::JsonNode> copyJson(const std::shared_ptr<json::JsonNode>& source)
    {
        if (!source)
        {
            return {};
        }
        auto copy = std::make_shared<json::JsonNode>(*source);
        if (copy->isObject())
        {
            for (auto& [key, value] : copy->objectValue())
            {
                value = copyJson(value);
            }
        }
        else if (copy->isList())
        {
            for (auto& value : copy->listValue())
            {
                value = copyJson(value);
            }
        }
        return copy;
    }

    static void copyTree(const NodeList& source, NodeList& destination)
    {
        for (std::size_t i = 0; i < source.size(); ++i)
        {
            const auto& original = source.at(i);
            auto copy = makeNode(original.type());
            copyValues(original, *copy);
            copy->_metadata = copyJson(original._metadata);
            if (original.type() == NodeType::Group)
            {
                copyTree(static_cast<const GroupNode&>(original).children(), static_cast<GroupNode&>(*copy).children());
            }
            else if (original.type() == NodeType::Material)
            {
                auto& material = static_cast<MaterialNode&>(*copy);
                material._properties = copyJson(material._properties);
            }
            destination.append(std::move(copy));
        }
    }

    static void copyValues(const Node& from, Node& to)
    {
        to._uuid = from._uuid;
        to._id = from._id;
        to._name = from._name;
        to._hidden = from._hidden;
        to._icon = from._icon;
        to._metadata = from._metadata;
        if (from.type() == NodeType::Model)
        {
            static_cast<ModelNode&>(to)._file = static_cast<const ModelNode&>(from)._file;
        }
        else if (from.type() == NodeType::Material)
        {
            const auto& original = static_cast<const MaterialNode&>(from);
            auto& target = static_cast<MaterialNode&>(to);
            target._properties = original._properties;
            target._textures = original._textures;
        }
    }

    static void swapValues(Node& a, Node& b) noexcept
    {
        using std::swap;
        swap(a._uuid, b._uuid);
        swap(a._id, b._id);
        swap(a._name, b._name);
        swap(a._hidden, b._hidden);
        swap(a._icon, b._icon);
        swap(a._metadata, b._metadata);
        if (a.type() == NodeType::Model)
        {
            swap(static_cast<ModelNode&>(a)._file, static_cast<ModelNode&>(b)._file);
        }
        else if (a.type() == NodeType::Material)
        {
            auto& first = static_cast<MaterialNode&>(a);
            auto& second = static_cast<MaterialNode&>(b);
            swap(first._properties, second._properties);
            swap(first._textures, second._textures);
        }
    }

    static void synchronize(NodeList& current, NodeList& persisted) noexcept
    {
        for (std::size_t index = 0; index < current.size(); ++index)
        {
            auto& node = current.at(index);
            auto& saved = persisted.at(index);
            swapValues(node, saved);
            if (node.type() == NodeType::Group)
            {
                synchronize(static_cast<GroupNode&>(node).children(), static_cast<GroupNode&>(saved).children());
            }
        }
    }

    static ResourceReference reference(const std::filesystem::path& directory,
        const std::filesystem::path& relative)
    {
        return ResourceReference::fromLibrary(directory, relative);
    }

    static void assignMaterial(MaterialNode& material, const utils::MaterialModifier& modifier,
        const std::filesystem::path& directory)
    {
        material.assign(modifier, directory);
    }

    static const auto& textures(const MaterialNode& material)
    {
        return material._textures;
    }

    // Copy the authored fields before the writer substitutes relocated texture paths.
    static json::JsonObject materialProperties(const MaterialNode& material)
    {
        return material._properties->objectValue();
    }
};

}
