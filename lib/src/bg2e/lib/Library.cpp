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

#include <bg2e/lib/Library.hpp>
#include <bg2e/utils/MaterialModifierDraft.hpp>

#include "LibraryPaths.hpp"

#include <array>
#include <random>
#include <stdexcept>
#include <utility>

namespace bg2e::lib {
namespace {
namespace fs = std::filesystem;

std::string generateUuid()
{
    std::random_device random;
    std::uniform_int_distribution<unsigned int> byte(0, 255);
    std::array<unsigned int, 16> bytes{};
    for (auto& value : bytes)
    {
        value = byte(random);
    }
    bytes[6] = (bytes[6] & 0x0f) | 0x40;
    bytes[8] = (bytes[8] & 0x3f) | 0x80;

    constexpr std::string_view hex = "0123456789abcdef";
    std::string uuid;
    uuid.reserve(36);
    for (std::size_t index = 0; index < bytes.size(); ++index)
    {
        if (index == 4 || index == 6 || index == 8 || index == 10)
        {
            uuid += '-';
        }
        uuid += hex[bytes[index] >> 4];
        uuid += hex[bytes[index] & 0x0f];
    }
    return uuid;
}

bool contains(const Node& node, const Node* target)
{
    if (&node == target)
    {
        return true;
    }
    if (node.type() == NodeType::Group)
    {
        const auto& children = static_cast<const GroupNode&>(node).children();
        for (std::size_t index = 0; index < children.size(); ++index)
        {
            if (contains(children.at(index), target))
            {
                return true;
            }
        }
    }
    return false;
}

const Node* findUuid(const NodeList& nodes, std::string_view uuid)
{
    for (std::size_t index = 0; index < nodes.size(); ++index)
    {
        const auto& node = nodes.at(index);
        if (node.uuid() == uuid)
        {
            return &node;
        }
        if (node.type() == NodeType::Group)
        {
            if (auto* found = findUuid(static_cast<const GroupNode&>(node).children(), uuid))
            {
                return found;
            }
        }
    }
    return nullptr;
}

bool collectIds(const NodeList& nodes, const Node& target, std::string& path)
{
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const auto& node = nodes.at(i);
        const auto& id = node.id();
        if (id.empty() || id == "." || id == ".." || id.find('/') != id.npos ||
            id.find('\\') != id.npos || id.find('\0') != id.npos)
        {
            continue;
        }
        const auto length = path.size();
        if (length)
        {
            path += '/';
        }
        path += id;
        const auto* group = dynamic_cast<const GroupNode*>(&node);
        if (&node == &target || (group && collectIds(group->children(), target, path)))
        {
            return true;
        }
        path.resize(length);
    }
    return false;
}

const Node* findPath(const NodeList& nodes, std::string_view path, const Node* skip = nullptr)
{
    const auto slash = path.find('/');
    const auto id = path.substr(0, slash);
    if (id.empty())
    {
        return nullptr;
    }
    for (std::size_t index = 0; index < nodes.size(); ++index)
    {
        const auto& node = nodes.at(index);
        if (&node != skip && node.id() == id)
        {
            if (slash == std::string_view::npos)
            {
                return &node;
            }
            if (node.type() == NodeType::Group)
            {
                const auto& children = static_cast<const GroupNode&>(node).children();
                if (auto* found = findPath(children, path.substr(slash + 1), skip))
                {
                    return found;
                }
            }
        }
    }
    return nullptr;
}

}

ResourceReference::ResourceReference(const fs::path& file)
    : _path(file), _source(file.empty() ? fs::path{} : fs::absolute(file).lexically_normal())
{
}

ResourceReference ResourceReference::fromLibrary(const fs::path& directory,
    const fs::path& relative)
{
    ResourceReference ref;
    ref._path = relative;
    if (!relative.empty() && !relative.has_root_path())
    {
        const auto candidate = (directory / relative).lexically_normal();
        if (detail::insideDirectory(directory, candidate))
        {
            ref._source = candidate;
            ref._libraryDirectory = directory;
        }
    }
    return ref;
}

ResourceStatus ResourceReference::status() const
{
    if (_path.empty())
    {
        return ResourceStatus::Unset;
    }
    return resolvedPath().empty() ? ResourceStatus::Broken : ResourceStatus::Available;
}

fs::path ResourceReference::resolvedPath() const
{
    std::error_code error;
    if (_source.empty() || _source.native().find(fs::path::value_type{}) != fs::path::string_type::npos ||
        !fs::is_regular_file(_source, error))
    {
        return {};
    }
    if (!_libraryDirectory.empty())
    {
        const auto canonicalRoot = fs::weakly_canonical(_libraryDirectory, error);
        if (error)
        {
            return {};
        }
        const auto canonicalSource = fs::canonical(_source, error);
        if (error || !detail::insideDirectory(canonicalRoot, canonicalSource))
        {
            return {};
        }
    }
    return _source;
}

NodeHandle::NodeHandle(const std::shared_ptr<Node*>& target) : _target(target)
{
}

Node* NodeHandle::get() const
{
    const auto target = _target.lock();
    return target ? *target : nullptr;
}

Node::Node(NodeType type) : _type(type), _uuid(generateUuid())
{
}

void Node::setUuid(std::string uuid)
{
    _uuid = uuid.empty() ? generateUuid() : std::move(uuid);
}

void Node::setId(std::string id)
{
    _id = std::move(id);
}

void Node::setName(std::string name)
{
    _name = std::move(name);
}

void Node::setHidden(bool hidden)
{
    _hidden = hidden;
}

void Node::setIcon(ResourceReference icon)
{
    _icon = std::move(icon);
}

void Node::setMetadata(std::shared_ptr<json::JsonNode> metadata)
{
    _metadata = std::move(metadata);
}

NodeHandle Node::handle()
{
    if (!_handleTarget)
    {
        _handleTarget = std::make_shared<Node*>(this);
    }
    return NodeHandle(_handleTarget);
}

Node& NodeList::at(std::size_t index)
{
    return *_nodes.at(index);
}

const Node& NodeList::at(std::size_t index) const
{
    return *_nodes.at(index);
}

Node& NodeList::append(std::unique_ptr<Node>&& node)
{
    return insert(size(), std::move(node));
}

Node& NodeList::insert(std::size_t index, std::unique_ptr<Node>&& node)
{
    if (index > size())
    {
        throw std::out_of_range("Library node index");
    }
    if (!node || (_owner && contains(*node, _owner)))
    {
        throw std::invalid_argument("Cannot insert a null node or make a group contain itself");
    }
    return **_nodes.insert(_nodes.begin() + index, std::move(node));
}

std::unique_ptr<Node> NodeList::remove(std::size_t index)
{
    auto node = std::move(_nodes.at(index));
    _nodes.erase(_nodes.begin() + index);
    invalidateHandles(*node);
    return node;
}

void NodeList::invalidateHandles(Node& node)
{
    node._handleTarget.reset();
    if (node.type() == NodeType::Group)
    {
        auto& children = static_cast<GroupNode&>(node).children();
        for (auto& child : children._nodes)
        {
            invalidateHandles(*child);
        }
    }
}

GroupNode::GroupNode() : Node(NodeType::Group), _children(this)
{
}

ModelNode::ModelNode() : Node(NodeType::Model)
{
}

void ModelNode::setFile(ResourceReference file)
{
    _file = std::move(file);
}

MaterialNode::MaterialNode() : Node(NodeType::Material)
{
}

utils::MaterialModifier MaterialNode::materialModifier() const
{
    if (!_properties)
    {
        return utils::MaterialModifier(std::shared_ptr<json::JsonNode>{});
    }
    auto properties = _properties->objectValue();
    for (const auto& [key, reference] : _textures)
    {
        const auto source = reference.resolvedPath();
        if (!source.empty())
        {
            properties.emplace(key, json::JSON(source.string()));
        }
    }
    return utils::MaterialModifier(json::JSON(std::move(properties)));
}

void MaterialNode::setMaterialModifier(const utils::MaterialModifier& modifier)
{
    assign(modifier, {});
}

void MaterialNode::assign(const utils::MaterialModifier& modifier, const fs::path& libraryDirectory)
{
    auto properties = modifier.libraryProperties();
    decltype(_textures) textures;
    if (properties)
    {
        auto& object = properties->objectValue();
        for (const auto& property : utils::MaterialModifierDraft::fields())
        {
            if (property.type != utils::MaterialModifierDraft::FieldType::Texture)
            {
                continue;
            }
            const std::string key(property.name);
            if (const auto field = object.find(key); field != object.end())
            {
                const fs::path path = field->second->stringValue();
                auto ref = libraryDirectory.empty()
                    ? ResourceReference(modifier.libraryBasePath() / path)
                    : ResourceReference::fromLibrary(libraryDirectory, path);
                textures.emplace(key, std::move(ref));
                object.erase(field);
            }
        }
    }
    _properties = std::move(properties);
    _textures = std::move(textures);
}

const ResourceReference* MaterialNode::textureReference(std::string_view property) const
{
    const auto found = _textures.find(property);
    return found == _textures.end() ? nullptr : &found->second;
}

Node* Library::findByUuid(std::string_view uuid)
{
    return const_cast<Node*>(std::as_const(*this).findByUuid(uuid));
}

const Node* Library::findByUuid(std::string_view uuid) const
{
    return findUuid(_root, uuid);
}

Node* Library::findByIdPath(std::string_view path)
{
    return const_cast<Node*>(std::as_const(*this).findByIdPath(path));
}

const Node* Library::findByIdPath(std::string_view path) const
{
    return findPath(_root, path);
}

std::string Library::idPath(const Node& node) const
{
    std::string path;
    if (!collectIds(_root, node, path) || path.starts_with("@library/") || !hasUniqueIdPath(path))
    {
        return {};
    }
    return path;
}

bool Library::hasUniqueIdPath(std::string_view path) const
{
    const auto* first = findByIdPath(path);
    return first && !findPath(_root, path, first);
}

}
