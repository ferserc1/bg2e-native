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

#include <bg2e/json/JsonNode.hpp>
#include <bg2e/utils/MaterialModifier.hpp>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace bg2e::lib {

namespace detail {
struct LibraryCodec;
class DetachedNodes;
}

enum class NodeType
{
    Group,
    Model,
    Material
};

enum class ResourceStatus
{
    Unset,
    Available,
    Broken
};

// Keeps the authored name for diagnostics, even if it cannot be resolved.
class BG2E_API ResourceReference {
  public:
    ResourceReference() = default;
    explicit ResourceReference(const std::filesystem::path& file);

    const std::filesystem::path& path() const { return _path; }
    ResourceStatus status() const;
    // Returns an empty path for unset or broken references.
    std::filesystem::path resolvedPath() const;

  private:
    friend struct detail::LibraryCodec;
    friend class MaterialNode;

    static ResourceReference fromLibrary(const std::filesystem::path& directory,
        const std::filesystem::path& relative);

    std::filesystem::path _path;
    std::filesystem::path _source;
    std::filesystem::path _libraryDirectory;
};

class Node;

// Non-owning edit target for use on the catalog's owning thread.
class BG2E_API NodeHandle {
  public:
    NodeHandle() = default;

    // Returns nullptr after removal, including removal of an ancestor or catalog.
    // Re-inserting a removed node does not revive its previous handles.
    Node* get() const;

  private:
    friend class Node;
    explicit NodeHandle(const std::shared_ptr<Node*>& target);

    std::weak_ptr<Node*> _target;
};

class BG2E_API Node {
  public:
    virtual ~Node() = default;
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;

    NodeType type() const { return _type; }
    const std::string& uuid() const { return _uuid; }
    const std::string& id() const { return _id; }
    const std::string& name() const { return _name; }
    bool hidden() const { return _hidden; }
    const ResourceReference& icon() const { return _icon; }
    const std::shared_ptr<json::JsonNode>& metadata() const { return _metadata; }

    // An empty UUID requests a fresh generated UUID.
    void setUuid(std::string uuid);
    void setId(std::string id);
    void setName(std::string name);
    void setHidden(bool hidden);
    void setIcon(ResourceReference icon);
    void setMetadata(std::shared_ptr<json::JsonNode> metadata);

    NodeHandle handle();

  private:
    friend class GroupNode;
    friend class ModelNode;
    friend class MaterialNode;
    friend class NodeList;
    friend struct detail::LibraryCodec;
    explicit Node(NodeType type);

    NodeType _type;
    std::string _uuid;
    std::string _id;
    std::string _name;
    bool _hidden = false;
    ResourceReference _icon;
    std::shared_ptr<json::JsonNode> _metadata;
    std::shared_ptr<Node*> _handleTarget;
};

// Owns ordered nodes. References remain stable when their owning pointers move.
class BG2E_API NodeList {
  public:
    std::size_t size() const { return _nodes.size(); }
    Node& at(std::size_t index);
    const Node& at(std::size_t index) const;

    Node& append(std::unique_ptr<Node>&& node);
    Node& insert(std::size_t index, std::unique_ptr<Node>&& node);
    std::unique_ptr<Node> remove(std::size_t index);

  private:
    explicit NodeList(const Node* owner = nullptr) : _owner(owner) {}
    NodeList(NodeList&&) noexcept = default;
    NodeList& operator=(NodeList&&) noexcept = default;

    friend class Library;
    friend class GroupNode;
    friend class detail::DetachedNodes;

    static void invalidateHandles(Node& node);

    const Node* _owner;
    std::vector<std::unique_ptr<Node>> _nodes;
};

class BG2E_API GroupNode final : public Node {
  public:
    GroupNode();

    NodeList& children() { return _children; }
    const NodeList& children() const { return _children; }

  private:
    NodeList _children;
};

class BG2E_API ModelNode final : public Node {
  public:
    ModelNode();

    const ResourceReference& file() const { return _file; }
    void setFile(ResourceReference file);

  private:
    friend struct detail::LibraryCodec;

    ResourceReference _file;
};

class BG2E_API MaterialNode final : public Node {
  public:
    MaterialNode();

    utils::MaterialModifier materialModifier() const;
    void setMaterialModifier(const utils::MaterialModifier& modifier);
    bool hasMaterialModifier() const { return static_cast<bool>(_properties); }
    // Returns the texture reference for a modifier property, if defined.
    const ResourceReference* textureReference(std::string_view property) const;

  private:
    friend struct detail::LibraryCodec;

    void assign(const utils::MaterialModifier& modifier,
        const std::filesystem::path& libraryDirectory);

    std::shared_ptr<json::JsonNode> _properties;
    std::map<std::string, ResourceReference, std::less<>> _textures;
};

class BG2E_API Library {
  public:
    Library() = default;

    NodeList& root() { return _root; }
    const NodeList& root() const { return _root; }

    Node* findByUuid(std::string_view uuid);
    const Node* findByUuid(std::string_view uuid) const;
    Node* findByIdPath(std::string_view path);
    const Node* findByIdPath(std::string_view path) const;
    // Counts complete matches, including hidden nodes and all node types.
    bool hasUniqueIdPath(std::string_view path) const;
    // Bare slash-separated IDs. Empty for foreign, invalid or ambiguous entries.
    std::string idPath(const Node& node) const;

  private:
    NodeList _root;
};

}
