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
#include <bg2e/scene/ComponentIssues.hpp>
#include <bg2e/math/projections.hpp>
#include <bg2e/app/KeyEvent.hpp>
#include <bg2e/json/JsonNode.hpp>

#include <functional>
#include <string>
#include <filesystem>

#define BG2E_SCENE_COMP_CLASS_NAME(c) typeid(*c).name()

namespace bg2e {

namespace draw {
class Engine;
}

namespace scene {

class Node;
class Scene;
class PhysicsDomainComponent;
class RigidBodyComponent;
class ColliderComponent;
class TriggerComponent;

struct SceneLoadProgress;

struct CollisionInfo {
    glm::vec3 point{0};  // World-space contact midpoint.
    glm::vec3 normal{0}; // World-space unit normal toward the recipient.
    float relativeSpeed = 0; // Relative point velocity magnitude in m/s.
};

class BG2E_API Component : public std::enable_shared_from_this<Component> {
    friend class Node;

  public:
    virtual ~Component() = default;

    inline Node* ownerNode() const
    {
        return _owner;
    }
    // Nearest domain, including the current node. Other shortcuts are local.
    Node* physicsDomainNode();
    PhysicsDomainComponent* physicsDomain();
    RigidBodyComponent* rigidBody();
    ColliderComponent* collider();
    TriggerComponent* trigger();

    // Delegate deferred operations to the owner. False means there is no owner.
    bool spawn(std::shared_ptr<Node> child);
    bool spawn(std::shared_ptr<Node> child, std::function<void(Node*)> callback);
    bool despawn();
    bool despawn(std::function<void(Node*)> callback);

    Scene* scene();

    uint32_t priority() const
    {
        return _priority;
    }
    void setPriority(uint32_t newPriority);

    // Use it to prevent serialization of this component on save scenes
    void setIgnoreSerialization(bool s)
    {
        _ignoreSerialization = s;
    }
    [[nodiscard]] bool ignoreSerialization() const
    {
        return _ignoreSerialization;
    }

    virtual void resizeViewport(const math::Viewport&)
    {
    }

    virtual void animate(float /* delta */)
    {
    }

    virtual void update(float /* delta */)
    {
    }

    // Enabled participants start in traversal order with the initial player
    // selected. Stop runs in reverse order, including a failed start callback.
    virtual void simulationStarted()
    {
    }
    virtual void simulationStopped() noexcept
    {
    }

    // Once per running simulation update, before any fixed steps.
    // Delta is the full scene frame duration in seconds.
    virtual void simulationUpdate(float /* delta */)
    {
    }

    virtual void beforePhysicsStep(float /* delta */)
    {
    }
    virtual void afterPhysicsStep(float /* delta */)
    {
    }

    // Once per solid body pair on entry, after the frame's fixed steps.
    virtual void onCollisionEnter(std::weak_ptr<Node> /* thisNode */, std::weak_ptr<Node> /* otherNode */,
        const CollisionInfo& /* info */)
    {
    }

    // Delivered after the frame's fixed steps. Each side receives its own node
    // first. The peer may have expired by the time an exit is delivered.
    virtual void onTriggerEnter(std::weak_ptr<Node> /* thisNode */, std::weak_ptr<Node> /* otherNode */)
    {
    }
    virtual void onTriggerExit(std::weak_ptr<Node> /* thisNode */, std::weak_ptr<Node> /* otherNode */)
    {
    }

    bool setRelativeMouseMode(bool enabled);
    virtual void mouseCaptureLost() noexcept
    {
    }

    virtual void focusLost()
    {
    }
    virtual void relativeMouseMove(int /* dx */, int /* dy */)
    {
    }

    virtual void mouseMove(int /* x */, int /* y */)
    {
    }

    virtual void mouseButtonDown(int /* button */, int /* x */, int /* y */)
    {
    }

    virtual void mouseButtonUp(int /* button */, int /* x */, int /* y */)
    {
    }

    virtual void mouseWheel(int /* deltaX */, int /* deltaY */)
    {
    }

    virtual void keyDown(const app::KeyEvent& /* keyEvent */)
    {
    }

    virtual void keyUp(const app::KeyEvent& /* keyEvent */)
    {
    }

    // Each component declares its own conflicts during inspection. Supply a
    // message and a resolution hint for this component's inspector section.
    // Never use these read-only queries to gate attachment or load resources.
    virtual std::optional<ComponentIssue> checkCompatibility(const Component& other) const;
    virtual void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const;

    virtual std::string typeName() const = 0;

    // Returns a deep, independent copy of this component, detached from any node
    // (the returned component has no owner). Every subclass must implement it so a
    // node can be fully duplicated by copy, never by sharing state. Components that
    // own GPU/CPU resources (e.g. DrawableComponent) must duplicate those resources
    // rather than share them. Runtime-only components whose state is per-instance
    // (selection ids, gizmo handles) return a fresh equivalent instead of a literal
    // copy. Implementations must leave _owner null; Node::addComponent adopts it.
    virtual std::shared_ptr<Component> clone() const = 0;

    // Representation only: no files, device, or resource realization. Unsupported
    // custom components fail explicitly until they implement this contract.
    virtual void deserialize(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& basePath);
    virtual std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& basePath);
    // Synchronous resource realization; stop frame/background producers first.
    virtual void loadResources(draw::Engine& engine, SceneLoadProgress* progress = nullptr);

    virtual std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& basePath);

  protected:
    void deserializeCommon(std::shared_ptr<json::JsonNode> jsonData);

    // Weak ptr to avoid circular references
    Node* _owner = nullptr;

    uint32_t _priority = 0;

    bool _ignoreSerialization = false;

    virtual void willAddToNode(Node*)
    {
    }
    virtual void didAddToNode(Node*)
    {
    }
    virtual void willRemoveFromNode(Node*)
    {
    }
    virtual void didRemoveFromNode(Node*)
    {
    }
};

extern BG2E_API std::string componentName(Component* comp);

#define BG2E_COMPONENT_TYPE_NAME(typeNameString) \
    static std::string staticTypeName()          \
    {                                            \
        return typeNameString;                   \
    }                                            \
    std::string typeName() const override        \
    {                                            \
        return typeNameString;                   \
    }

}
}
