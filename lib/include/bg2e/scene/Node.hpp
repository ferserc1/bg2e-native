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

#include <bg2e/common.hpp>

#include <bg2e/scene/Component.hpp>
#include <bg2e/scene/NodeVisitor.hpp>
#include <bg2e/json/JsonNode.hpp>

#include <vector>
#include <memory>
#include <string>
#include <functional>
#include <unordered_map>
#include <type_traits>
#include <filesystem>

#include <bg2e/scene/TransformComponent.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <bg2e/scene/LightComponent.hpp>

namespace bg2e::db::detail {
struct PrefabRoot;
}

namespace bg2e::db {
class LibraryResolver;
}

namespace bg2e {

namespace scene {

class Scene;
class PlayerControllerComponent;

using SceneProgressCallback = std::function<void(const std::string& nodeName, int processed, int total)>;

struct SceneLoadProgress {
    SceneProgressCallback callback;
    int loaded = 0;
    int total = 0;
};

struct SceneSaveProgress {
    SceneProgressCallback callback;
    int saved = 0;
    int total = 0;
};

class BG2E_API Node : public std::enable_shared_from_this<Node> {
    friend class Scene;

  public:
    Node();
    Node(const std::string& name);
    virtual ~Node();

    inline const std::string& name() const
    {
        return _name;
    }
    inline void setName(const std::string& name)
    {
        _name = name;
    }
    // Persistent scene ID. New nodes and ordinary clones receive fresh UUIDs.
    inline const std::string& identifier() const
    {
        return _identifier;
    }
    inline bool disabled() const
    {
        return _disabled;
    }
    inline void setDisabled(bool d = true)
    {
        if (_disabled != d)
        {
            _disabled = d;
            invalidateCameraSearch();
        }
    }
    inline bool enabled() const
    {
        return !_disabled;
    }
    inline void setEnabled(bool e = true)
    {
        setDisabled(!e);
    }
    inline bool steady() const
    {
        return _steady;
    }
    inline void setSteady(bool s)
    {
        _steady = s;
    }

    // Editor-only visibility. Not exposed to the TypeScript API.
    bool visible() const
    {
        return _visible;
    }
    void setVisible(bool visible)
    {
        _visible = visible;
    }
    bool effectivelyVisible() const;

    // Nearest domain, including the current node. Other shortcuts are local.
    Node* physicsDomainNode();
    PhysicsDomainComponent* physicsDomain();
    RigidBodyComponent* rigidBody();
    ColliderComponent* collider();
    TriggerComponent* trigger();

    // Queue a fully prepared detached subtree at the next main-loop safe update.
    void spawn(std::shared_ptr<Node> child);
    void spawn(std::shared_ptr<Node> child, std::function<void(Node*)> callback);

    // SDK only. Request a BG2 or prefab by bare catalog ID path. Prepare runs
    // on the detached, realized node at a safe update, before physics attachment.
    // True means requested. Only the optional completion confirms attachment.
    bool spawnFromLibrary(const std::string& idPath, std::function<void(Node&)> prepare = {},
        std::function<void(Node*)> onSpawned = {});

    void despawn();
    void despawn(std::function<void(Node*)> callback);

    void addChild(Node* node);
    void addChild(std::shared_ptr<Node> node);
    void removeChild(const std::shared_ptr<Node>& node);
    const std::vector<std::shared_ptr<Node>>& children() const;
    void clearChildren();

    // Atomic placement publication. All affected parents must be supplied;
    // children may move only between those parents or detached ownership.
    // Validation/allocation precedes publication. The caller refreshes scene
    // camera/light/environment references after a successful batch.
    struct ChildList {
        std::shared_ptr<Node> parent;
        std::vector<std::shared_ptr<Node>> children;
    };
    static void setChildLists(std::vector<ChildList> lists);

    // Restores exact membership and equal-priority insertion order. Components
    // must be detached or already owned by this node. Runs attach/detach hooks;
    // callers must treat a throwing hook as requiring explicit recovery.
    void setComponentsOrdered(const std::vector<std::shared_ptr<Component>>& components);

    Node* parent()
    {
        return _parent;
    }

    // Allow incompatible components to coexist. Do not query compatibility
    // during attachment. Components report conflicts when the node is inspected.
    void addComponent(Component* comp);
    void addComponent(std::shared_ptr<Component> comp);

    template <typename ComponentT>
    void addComponent(std::unique_ptr<ComponentT> comp)
    {
        addComponent(std::shared_ptr<Component>(std::move(comp)));
    }

    void removeComponent(std::shared_ptr<Component> comp);
    const std::unordered_map<std::string, std::shared_ptr<Component>>& components() const;
    const std::vector<std::shared_ptr<Component>>& orderedComponents() const;

    template <typename ComponentT>
    ComponentT* getComponent()
    {
        // A player reference identifies a node. Its first controller wins
        // even when a concrete base controller also exists on the node.
        if constexpr (!std::is_same_v<ComponentT, PlayerControllerComponent>)
        {
            if (auto it = _components.find(typeid(ComponentT).name()); it != _components.end())
            {
                return dynamic_cast<ComponentT*>(it->second.get());
            }
        }
        sortComponents();
        for (const auto& component : _orderedComponents)
        {
            if (auto result = dynamic_cast<ComponentT*>(component.get()))
            {
                return result;
            }
        }
        return nullptr;
    }

    void setComponentsOrderDirty() const
    {
        _componentsOrderDirty = true;
    }

    inline TransformComponent* transform()
    {
        return getComponent<TransformComponent>();
    }
    inline DrawableComponent* drawable()
    {
        for (const auto& component : orderedComponents())
        {
            auto drawable = dynamic_cast<DrawableComponent*>(component.get());
            if (drawable && drawable->isSceneGeometry())
            {
                return drawable;
            }
        }
        return nullptr;
    }

    inline DrawableInstanceComponent* drawableInstance()
    {
        return getComponent<DrawableInstanceComponent>();
    }

    inline DrawableRenderComponent* drawableRender()
    {
        for (const auto& component : orderedComponents())
        {
            auto* renderable = dynamic_cast<DrawableRenderComponent*>(component.get());
            if (renderable && renderable->isSceneGeometry())
            {
                return renderable;
            }
        }
        return nullptr;
    }

    inline CameraComponent* camera()
    {
        return getComponent<CameraComponent>();
    }
    inline EnvironmentComponent* environment()
    {
        return getComponent<EnvironmentComponent>();
    }
    inline LightComponent* light()
    {
        return getComponent<LightComponent>();
    }

    // Nearest explicit document scope, inherited by children. Independent of UI.
    std::shared_ptr<draw::DrawableCache> drawableCacheContext() const;
    void setDrawableCacheContext(std::shared_ptr<draw::DrawableCache> cache);
    // Internal document reloads retain prior library residency independently of
    // newly loaded owners. True New/Open starts with no retained contexts.
    void retainDrawableCacheContext(std::shared_ptr<draw::DrawableCache> cache);
    const std::vector<std::shared_ptr<draw::DrawableCache>>& retainedDrawableCacheContexts() const noexcept;

    void accept(NodeVisitor* visitor);
    void acceptReverse(NodeVisitor* visitor);

    glm::mat4 worldMatrix();
    glm::mat4 invertedWorldMatrix();
    glm::vec3 worldPosition();
    glm::vec3 forwardVector();
    glm::vec3 rightVector();
    glm::vec3 upVector();

    Node* sceneRoot();

    // Returns a deep, independent copy of this node: a fresh node (with its own
    // unique identifier) carrying a deep copy of every component (see
    // Component::clone()) and a recursively cloned copy of the whole child
    // subtree. The returned node is detached: it has no parent and belongs to no
    // scene until it is added to one. The node name is copied verbatim; rename the
    // result afterwards if a distinct name is required.
    [[nodiscard]] std::shared_ptr<Node> clone() const;

    // Detached node with only the same name and ID, for a separate scene tree.
    // Use clone() when inserting a duplicate into the original tree.
    [[nodiscard]] std::shared_ptr<Node> createSnapshotNode() const;

    inline Scene* scene()
    {
        return sceneRoot()->_scene;
    }

    void deserialize(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& basePath,
        SceneLoadProgress* progress = nullptr);
    void deserialize(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& basePath,
        draw::Engine& engine, SceneLoadProgress* progress = nullptr);
    // When attached, prepares all owning-scene fonts before any component load.
    // Detached subtrees with font declarations must first be adopted by a Scene.
    void loadResources(draw::Engine& engine, SceneLoadProgress* progress = nullptr);
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& basePath,
        SceneSaveProgress* progress = nullptr);

  protected:
    std::vector<std::shared_ptr<Node>> _children;
    Node* _parent = nullptr;
    std::shared_ptr<draw::DrawableCache> _drawableCacheContext;
    std::vector<std::shared_ptr<draw::DrawableCache>> _retainedDrawableCaches;
    Scene* _scene = nullptr;

    std::unordered_map<std::string, std::shared_ptr<Component>> _components;
    mutable std::vector<std::shared_ptr<Component>> _orderedComponents;
    mutable bool _componentsOrderDirty = false;

    std::string _name;
    std::string _identifier;
    bool _disabled = false;
    bool _steady = false;
    bool _visible = true;

    void sortComponents() const;

  private:
    friend class PlayerControllerComponent;
    friend struct db::detail::PrefabRoot;
    uint64_t _cameraRevision = 0;

    void invalidateCameraSearch() noexcept;

    void deserializeTree(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& basePath,
        SceneLoadProgress* progress, std::unordered_map<std::string, Node*>& references);
    void deserializeTree(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& basePath,
        SceneLoadProgress* progress, std::unordered_map<std::string, Node*>& references,
        const db::LibraryResolver& resolver);

    static std::string newIdentifier();
    using RestoreComponent = std::function<std::shared_ptr<Component>(
        const std::shared_ptr<json::JsonNode>&, const std::string&)>;
    void restoreNode(const std::shared_ptr<json::JsonNode>& data, SceneLoadProgress* progress,
        std::unordered_map<std::string, Node*>& references, const RestoreComponent& create);
    void restoreTree(const std::shared_ptr<json::JsonNode>& data, SceneLoadProgress* progress,
        std::unordered_map<std::string, Node*>& references, const RestoreComponent& create);

    void queueSpawn(std::function<std::shared_ptr<Node>(Node&)> create, std::function<void(Node*)> callback);

    void addComponentImpl(std::shared_ptr<Component> comp, bool restoring);
};

}
}
