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

#include <bg2e/scene/PrimitiveDrawableComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/db/LibraryPrefab.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/db/scene_bg2.hpp>
#include <bg2e/draw/DrawableCache.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/ComponentEditing.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/TransformVisitor.hpp>
#include <bg2e/scene/FindNodeVisitor.hpp>

#include <bg2e/base/Log.hpp>
#include <bg2e/scene/Scene.hpp>

#include <algorithm>
#include <random>
#include <stdexcept>
#include <typeinfo>
#include <unordered_set>

#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/TriggerComponent.hpp>
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/physics/SimulationDelegate.hpp>

#include "../db/ModelDependencies.hpp"
#include "../db/PrefabImport.hpp"

namespace bg2e::scene {

Node* Node::physicsDomainNode()
{
    auto* domain = physicsDomain();
    return domain ? domain->ownerNode() : nullptr;
}

PhysicsDomainComponent* Node::physicsDomain()
{
    for (auto* node = this; node; node = node->parent())
    {
        if (auto* domain = node->getComponent<PhysicsDomainComponent>())
        {
            return domain;
        }
    }
    return nullptr;
}

RigidBodyComponent* Node::rigidBody()
{
    return getComponent<RigidBodyComponent>();
}

ColliderComponent* Node::collider()
{
    return getComponent<ColliderComponent>();
}

TriggerComponent* Node::trigger()
{
    return getComponent<TriggerComponent>();
}

void Node::spawn(std::shared_ptr<Node> child)
{
    spawn(std::move(child), {});
}

void Node::spawn(std::shared_ptr<Node> child, std::function<void(Node*)> callback)
{
    if (!child || child->parent() || child->scene())
    {
        return;
    }
    queueSpawn([child = std::move(child)](Node&)
    {
        return child;
    }, std::move(callback));
}

bool Node::spawnFromLibrary(const std::string& idPath, std::function<void(Node&)> prepare,
    std::function<void(Node*)> onSpawned)
{
    const auto* loop = app::MainLoop::current();
    if (!loop || loop->mode() == app::ApplicationMode::Standalone)
    {
        bg2e_log_warning << "spawnFromLibrary requires an SDK host: " << idPath << bg2e_log_end;
        return false;
    }
    const auto cache = drawableCacheContext();
    if (!scene() || !cache || !cache->active())
    {
        bg2e_log_warning << "Cannot spawn " << idPath << " without a scene and active drawable cache" << bg2e_log_end;
        return false;
    }
    try
    {
        auto resolver = std::make_shared<db::LibraryResolver>();
        const auto* model = dynamic_cast<const lib::ModelNode*>(&resolver->node(idPath));
        if (!model)
        {
            bg2e_log_warning << "Expected a model or prefab at " << idPath << bg2e_log_end;
            return false;
        }
        const auto extension = db::detail::lowercaseExtension(model->file().resolvedPath());
        const bool prefab = extension == ".json" || extension == ".bg2prefab";
        const auto file = prefab ? resolver->prefabFile(idPath) : resolver->modelFile(idPath);
        queueSpawn([idPath, file, prefab, cache, resolver, prepare = std::move(prepare)]
            (Node& parent) -> std::shared_ptr<Node>
        {
            if (resolver->snapshot() != db::LibraryResolver().snapshot() ||
                parent.drawableCacheContext() != cache || !cache->active())
            {
                return {};
            }
            std::shared_ptr<Node> child;
            if (prefab)
            {
                child = db::LibraryPrefab::instantiate(*resolver, idPath, cache);
                if (!child)
                {
                    return {};
                }
            }
            else
            {
                const std::unique_ptr<db::Bg2Mesh> mesh(db::loadMeshBg2(file));
                if (!mesh)
                {
                    throw std::runtime_error("Cannot load " + file.string());
                }
                child = db::instantiateLibraryBg2(*resolver, idPath, file, *mesh, *cache);
            }
            if (prepare)
            {
                prepare(*child);
            }
            return child;
        }, std::move(onSpawned));
        return true;
    }
    catch (const std::exception& error)
    {
        bg2e_log_warning << "Cannot spawn " << idPath << ": " << error.what() << bg2e_log_end;
        return false;
    }
}

void Node::queueSpawn(std::function<std::shared_ptr<Node>(Node&)> create, std::function<void(Node*)> callback)
{
    auto* loop = app::MainLoop::current();
    auto* source = scene();
    if (!loop || !source)
    {
        return;
    }
    auto generation = source->_mutationGeneration;
    loop->safeUpdateScene([weak = weak_from_this(), root = sceneRoot()->weak_from_this(), source, generation, revision = *generation,
        create = std::move(create), callback = std::move(callback)]
    {
        auto node = weak.lock();
        auto tree = root.lock();
        if (!tree || tree->_scene != source || !node || !FindNodeVisitor{}.belongsToScene(node.get(), tree.get()) ||
            generation != source->_mutationGeneration || revision != *generation)
        {
            return;
        }
        std::shared_ptr<Node> child;
        try
        {
            child = create(*node);
        }
        catch (const std::exception& error)
        {
            bg2e_log_warning << "Spawn preparation failed: " << error.what() << bg2e_log_end;
            return;
        }
        catch (...)
        {
            bg2e_log_warning << "Spawn preparation failed" << bg2e_log_end;
            return;
        }
        if (!child || child->parent() || child->scene() || child.get() == tree.get() ||
            tree->_scene != source || node->scene() != source || revision != *generation)
        {
            return;
        }
        node->addChild(child);
        try
        {
            if (source->_simulation)
            {
                source->_simulation->attachSubtree(*child);
            }
        }
        catch (const std::exception& error)
        {
            node->removeChild(child);
            bg2e_log_error << "Spawn failed: " << error.what() << bg2e_log_end;
            return;
        }
        catch (...)
        {
            node->removeChild(child);
            throw;
        }
        source->updateLights();
        source->updateEnvironment();
        if (callback)
        {
            callback(child.get());
        }
    });
}

void Node::despawn()
{
    despawn({});
}

void Node::despawn(std::function<void(Node*)> callback)
{
    auto* loop = app::MainLoop::current();
    auto* source = scene();
    if (!loop || !source || !parent())
    {
        return;
    }
    auto generation = source->_mutationGeneration;
    loop->safeUpdateScene([weak = weak_from_this(), root = sceneRoot()->weak_from_this(), source, generation, revision = *generation,
        expectedParent = parent()->weak_from_this(), callback = std::move(callback)]
    {
        auto node = weak.lock();
        auto tree = root.lock();
        if (!tree || tree->_scene != source || !node || !FindNodeVisitor{}.belongsToScene(node.get(), tree.get()) ||
            generation != source->_mutationGeneration || revision != *generation)
        {
            return;
        }
        auto parent = expectedParent.lock();
        if (!parent || node->parent() != parent.get())
        {
            return;
        }
        if (source->_simulation)
        {
            try
            {
                source->_simulation->validateRemoval(*node);
                source->_simulation->detachSubtree(*node);
            }
            catch (const std::exception& error)
            {
                bg2e_log_error << "Despawn failed: " << error.what() << bg2e_log_end;
                return;
            }
        }
        parent->removeChild(node);
        source->updateEnvironment();
        if (callback)
        {
            callback(node.get());
        }
    });
}


namespace {

bool primitiveConflict(const std::vector<std::shared_ptr<Component>>& members)
{
    const PrimitiveDrawableComponent* primitive = nullptr;
    for (const auto& member : members)
    {
        if (auto* candidate = dynamic_cast<PrimitiveDrawableComponent*>(member.get()))
        {
            if (primitive)
            {
                return true;
            }
            primitive = candidate;
        }
    }
    return primitive && std::ranges::any_of(members, [primitive](const auto& member)
    {
        return member && primitive->checkCompatibility(*member).has_value();
    });
}
}

std::string Node::newIdentifier()
{
    static thread_local std::random_device random;
    std::uniform_int_distribution<unsigned> byte(0, 255);
    constexpr char digits[] = "0123456789abcdef";
    std::string id;
    id.reserve(36);
    for (int i = 0; i < 16; ++i)
    {
        if (i == 4 || i == 6 || i == 8 || i == 10)
        {
            id += '-';
        }
        auto value = byte(random);
        if (i == 6)
        {
            value = (value & 0x0f) | 0x40;
        }
        else if (i == 8)
        {
            value = (value & 0x3f) | 0x80;
        }
        id += digits[value >> 4];
        id += digits[value & 0x0f];
    }
    return id;
}

Node::Node()
    : _identifier{newIdentifier()}
{
}

Node::Node(const std::string& name)
    : _name{name}, _identifier{newIdentifier()}
{
}

Node::~Node()
{
}

void Node::invalidateCameraSearch() noexcept
{
    for (auto* node = this; node; node = node->_parent)
    {
        ++node->_cameraRevision;
    }
}

void Node::addChild(Node* node)
{
    addChild(std::shared_ptr<Node>(node));
}

void Node::addChild(std::shared_ptr<Node> node)
{
    auto* previousScene = node->scene();
    _children.push_back(node);
    node->_parent = this;
    invalidateCameraSearch();
    auto* owner = scene();
    if (owner)
    {
        owner->invalidateTextFonts();
    }
    if (previousScene && previousScene != owner)
    {
        previousScene->invalidateTextFonts();
    }
}

void Node::setChildLists(std::vector<ChildList> lists)
{
    std::unordered_set<Scene*> affectedScenes;
    std::unordered_set<Node*> parents;
    std::unordered_map<Node*, Node*> proposed;
    for (const auto& list : lists)
    {
        if (!list.parent || !parents.insert(list.parent.get()).second)
        {
            throw std::invalid_argument("Child placement requires unique live parents");
        }
        if (auto* owner = list.parent->scene())
        {
            affectedScenes.insert(owner);
        }
    }
    for (const auto& list : lists)
    {
        for (const auto& child : list.children)
        {
            if (!child || child->_scene || child == list.parent || !proposed.emplace(child.get(), list.parent.get()).second ||
                (child->_parent && !parents.contains(child->_parent)))
            {
                throw std::invalid_argument("Invalid or multiply owned child placement");
            }
        }
    }
    // Removed children become detached in the proposed graph.
    for (const auto& list : lists)
    {
        for (const auto& child : list.parent->_children)
        {
            proposed.try_emplace(child.get(), nullptr);
        }
    }
    for (const auto& list : lists)
    {
        std::unordered_set<Node*> visited;
        for (auto* node = list.parent.get(); node;)
        {
            if (!visited.insert(node).second)
            {
                throw std::invalid_argument("Child placement would create a cycle");
            }
            auto found = proposed.find(node);
            node = found == proposed.end() ? node->_parent : found->second;
        }
    }
    // All publication below is allocation-free and invokes no component hooks.
    for (const auto& list : lists)
    {
        for (const auto& child : list.parent->_children)
        {
            child->_parent = nullptr;
        }
    }
    for (auto& list : lists)
    {
        list.parent->_children.swap(list.children);
        for (const auto& child : list.parent->_children)
        {
            child->_parent = list.parent.get();
        }
    }
    for (const auto& list : lists)
    {
        list.parent->invalidateCameraSearch();
    }
    for (auto* owner : affectedScenes)
    {
        owner->invalidateTextFonts();
    }
}


void Node::setComponentsOrdered(const std::vector<std::shared_ptr<Component>>& components)
{
    if (primitiveConflict(components))
    {
        bg2e_log_warning << "Conflicting procedural primitive placement on " << name() << bg2e_log_end;
        return;
    }
    std::unordered_map<std::string, std::shared_ptr<Component>> next;
    auto order = components;
    for (const auto& component : components)
    {
        const auto* instance = component.get();
        if (!component || (component->_owner && component->_owner != this) ||
            !next.emplace(typeid(*instance).name(), component).second)
        {
            throw std::invalid_argument("Component placement requires unique concrete types and valid owners");
        }
    }
    GeometryBuilderComponent::validatePlacement(*this, components, false);
    // Prepare order and hook lists before changing membership.
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b)
    {
        return a->priority() > b->priority();
    });
    std::vector<std::shared_ptr<Component>> removed, added;
    for (const auto& old : orderedComponents())
    {
        if (std::find(components.begin(), components.end(), old) == components.end())
        {
            removed.push_back(old);
        }
    }
    for (const auto& component : components)
    {
        if (component->_owner != this)
        {
            added.push_back(component);
        }
    }
    for (const auto& component : removed)
    {
        component->willRemoveFromNode(this);
    }
    for (const auto& component : added)
    {
        component->willAddToNode(this);
    }
    _components.swap(next);
    invalidateCameraSearch();
    _orderedComponents.swap(order);
    _componentsOrderDirty = false;
    for (const auto& component : removed)
    {
        component->_owner = nullptr;
    }
    for (const auto& component : added)
    {
        component->_owner = this;
    }
    // Membership remains inspectable if a callback throws; the command owner
    // reapplies its retained previous placement and reports failed compensation.
    for (const auto& component : removed)
    {
        component->didRemoveFromNode(this);
    }
    for (const auto& component : added)
    {
        component->didAddToNode(this);
    }
}


void Node::removeChild(const std::shared_ptr<Node>& node)
{
    if (!node)
    {
        return;
    }

    auto it = std::find(_children.begin(), _children.end(), node);
    if (it != _children.end())
    {
        _children.erase(it);
        invalidateCameraSearch();
    }

    node->_parent = nullptr;
    auto root = sceneRoot();
    if (root && root->scene())
    {
        root->scene()->invalidateTextFonts();
        root->scene()->updateLights();
    }
}

const std::vector<std::shared_ptr<Node>>& Node::children() const
{
    return _children;
}

std::shared_ptr<Node> Node::clone() const
{
    // A freshly constructed node already gets its own unique identifier; only the
    // user-visible state (name, enabled/steady/visible flags) is carried over.
    auto copy = std::make_shared<Node>(_name);
    copy->_drawableCacheContext = drawableCacheContext();
    copy->_retainedDrawableCaches = _retainedDrawableCaches;
    copy->_disabled = _disabled;
    copy->_steady = _steady;
    copy->_visible = _visible;

    // Deep copy every component. Component::clone() returns an unowned, independent
    // copy, so the new node shares no component state with this one.
    for (const auto& comp : orderedComponents())
    {
        copy->addComponentImpl(editing::cloneComponent(*comp), true);
    }

    // Recursively deep copy the child subtree.
    for (const auto& child : _children)
    {
        copy->addChild(child->clone());
    }

    return copy;
}

std::shared_ptr<Node> Node::createSnapshotNode() const
{
    auto copy = std::make_shared<Node>(_name);
    copy->_identifier = _identifier;
    return copy;
}

void Node::clearChildren()
{
    if (auto* owner = scene())
    {
        owner->invalidateTextFonts();
    }
    for (const auto& child : _children)
    {
        child->_parent = nullptr;
    }
    _children.clear();
    invalidateCameraSearch();
}

void Node::addComponent(Component* comp)
{
    addComponent(std::shared_ptr<Component>(comp));
}

void Node::addComponent(std::shared_ptr<Component> comp)
{
    addComponentImpl(std::move(comp), false);
}

void Node::addComponentImpl(std::shared_ptr<Component> comp, bool restoring)
{
    if (!comp.get())
    {
        bg2e_log_warning << "Trying to add null component to node " << name() << bg2e_log_end;
        return;
    }
    const auto* instance = comp.get();
    if (dynamic_cast<const PrimitiveDrawableComponent*>(instance) ||
        _components.contains(typeid(PrimitiveDrawableComponent).name()))
    {
        auto placement = orderedComponents();
        if (std::ranges::find(placement, comp) == placement.end())
        {
            placement.push_back(comp);
            if (primitiveConflict(placement))
            {
                bg2e_log_warning << "Procedural primitives require exclusive scene geometry on " << name() << bg2e_log_end;
                return;
            }
        }
    }
    auto* prevOwner = comp->_owner;
    if (prevOwner && prevOwner != this && prevOwner->_components.contains(typeid(GeometryBuilderComponent).name()))
    {
        const auto* renderable = dynamic_cast<const DrawableRenderComponent*>(instance);
        if (renderable && renderable->isSceneGeometry())
        {
            throw std::invalid_argument("Detach a geometry builder's Drawable owner before moving it");
        }
    }
    if (typeid(*instance) == typeid(GeometryBuilderComponent) ||
        (_components.contains(typeid(GeometryBuilderComponent).name()) &&
            dynamic_cast<const DrawableRenderComponent*>(instance)))
    {
        auto placement = orderedComponents();
        if (std::ranges::find(placement, comp) == placement.end())
        {
            placement.push_back(comp);
            GeometryBuilderComponent::validatePlacement(*this, placement, restoring);
        }
    }
    if (prevOwner)
    {
        comp->willRemoveFromNode(prevOwner);
    }
    comp->_owner = nullptr;
    if (prevOwner)
    {
        comp->didRemoveFromNode(prevOwner);
    }

    comp->willAddToNode(this);
    if (!restoring)
    {
        if (auto* builder = dynamic_cast<GeometryBuilderComponent*>(comp.get()))
        {
            // A fresh attachment cannot claim a Drawable added later by the user.
            builder->_ownsDrawable = false;
        }
    }
    auto plainPtr = comp.get();
    _components[BG2E_SCENE_COMP_CLASS_NAME(plainPtr)] = comp;
    _componentsOrderDirty = true;
    comp->_owner = this;
    invalidateCameraSearch();
    comp->didAddToNode(this);

    sortComponents();
}

void Node::removeComponent(std::shared_ptr<Component> comp)
{
    if (!comp)
    {
        return;
    }

    comp->willRemoveFromNode(this);
    auto plainPtr = comp.get();
    auto it = _components.find(BG2E_SCENE_COMP_CLASS_NAME(plainPtr));
    if (it != _components.end())
    {
        _components.erase(it);
        invalidateCameraSearch();
        _componentsOrderDirty = true;

        comp->_owner = nullptr;

        comp->didRemoveFromNode(this);
    }

    sortComponents();
}

const std::unordered_map<std::string, std::shared_ptr<Component>>& Node::components() const
{
    return _components;
}

const std::vector<std::shared_ptr<Component>>& Node::orderedComponents() const
{
    sortComponents();
    return _orderedComponents;
}

void Node::accept(NodeVisitor* visitor)
{
    if (!visitor->ignoreDisabled() || !_disabled)
    {
        visitor->visit(this);
        for (auto child : _children)
        {
            if (visitor->cancel())
            {
                return;
            }
            child->accept(visitor);
        }
        if (visitor->cancel())
        {
            return;
        }
        visitor->didVisit(this);
    }
}

void Node::acceptReverse(NodeVisitor* visitor)
{
    if (!visitor->ignoreDisabled() || !_disabled)
    {
        if (_parent)
        {
            _parent->acceptReverse(visitor);
        }
        visitor->visit(this);
    }
}

glm::mat4 Node::worldMatrix()
{
    TransformVisitor visitor;
    return visitor.getWorldMatrix(this);
}

glm::mat4 Node::invertedWorldMatrix()
{
    return glm::inverse(worldMatrix());
}

glm::vec3 Node::worldPosition()
{
    return glm::vec3(worldMatrix()[3]);
}

glm::vec3 Node::forwardVector()
{
    auto wm = worldMatrix();
    return glm::normalize(glm::mat3{wm} * glm::vec3{0.0f, 0.0f, 1.0f});
}

glm::vec3 Node::rightVector()
{
    auto wm = worldMatrix();
    return glm::normalize(glm::mat3{wm} * glm::vec3{1.0f, 0.0f, 0.0f});
}

glm::vec3 Node::upVector()
{
    auto wm = worldMatrix();
    return glm::normalize(glm::mat3{wm} * glm::vec3{0.0f, 1.0f, 0.0f});
}

bool Node::effectivelyVisible() const
{
    // Only the root holds the owning Scene pointer.
    const Node* root = this;
    bool shown = _visible;
    while (root->_parent)
    {
        root = root->_parent;
        shown = shown && root->_visible;
    }
    return shown || !root->_scene || !root->_scene->isEditing();
}

Node* Node::sceneRoot()
{
    if (_parent == nullptr)
    {
        return this;
    }
    return _parent->sceneRoot();
}

void Node::deserialize(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& basePath, SceneLoadProgress* progress)
{
    std::unordered_map<std::string, Node*> references;
    deserializeTree(jsonData, basePath, progress, references);
}

void Node::deserializeTree(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& basePath,
    SceneLoadProgress* progress, std::unordered_map<std::string, Node*>& references)
{
    deserializeTree(std::move(jsonData), basePath, progress, references, db::LibraryResolver::forDocument(basePath));
}

void Node::deserializeTree(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& basePath,
    SceneLoadProgress* progress, std::unordered_map<std::string, Node*>& references,
    const db::LibraryResolver& resolver)
{
    json::ObjectReader reader(jsonData);
    if (!reader.isValid())
    {
        throw std::invalid_argument("Node representation must be a JSON object");
    }

    restoreTree(jsonData, progress, references, [&](const auto& data, const std::string& label)
    {
        return std::shared_ptr<Component>(ComponentFactoryRegistry::get().create(data, basePath, resolver, label));
    });
}

void Node::restoreTree(const std::shared_ptr<json::JsonNode>& data, SceneLoadProgress* progress,
    std::unordered_map<std::string, Node*>& references, const RestoreComponent& create)
{
    restoreNode(data, progress, references, create);
    const json::ObjectReader reader(data);
    // Deserialize children recursively
    if (auto children = reader.getArray("children"))
    {
        for (std::size_t i = 0; i < children->size(); ++i)
        {
            auto childData = children->getObject(i);
            if (!childData)
            {
                bg2e_log_warning << "Skipping invalid child at index " << i << " in node " << _name << bg2e_log_end;
                continue;
            }
            auto childNode = std::make_shared<Node>();
            childNode->restoreTree(childData->node(), progress, references, create);
            addChild(childNode);
        }
    }
}

void Node::restoreNode(const std::shared_ptr<json::JsonNode>& data, SceneLoadProgress* progress,
    std::unordered_map<std::string, Node*>& references, const RestoreComponent& create)
{
    const json::ObjectReader reader(data);
    // Keep the constructor UUID for unassigned nodes and later duplicates.
    // The first occurrence owns both the saved identity and its references.
    if (auto id = reader.getString("id"); id && !id->empty())
    {
        if (references.emplace(*id, this).second)
        {
            _identifier = *id;
        }
        else
        {
            bg2e_log_warning << "Duplicate scene node ID '" << *id
                << "'. References keep the first node. Using new UUID " << _identifier
                << " for the duplicate." << bg2e_log_end;
        }
    }

    // Read basic node properties
    if (auto name = reader.getString("name"))
    {
        _name = *name;
    }

    // Fire callback before the heavy component/child work
    if (progress && progress->callback)
    {
        progress->callback(_name, progress->loaded, progress->total);
    }
    if (progress)
    {
        ++progress->loaded;
    }

    if (auto enabled = reader.getBool("enabled"))
    {
        setEnabled(*enabled);
    }
    _visible = reader.getBool("visible").value_or(true);
    if (auto steady = reader.getBool("steady"))
    {
        _steady = *steady;
    }

    // Deserialize components
    if (auto components = reader.getArray("components"))
    {
        for (std::size_t i = 0; i < components->size(); ++i)
        {
            auto compData = components->getObject(i);
            if (!compData)
            {
                bg2e_log_warning << "Skipping invalid component at index " << i << " in node " << _name << bg2e_log_end;
                continue;
            }
            if (auto comp = create(compData->node(), _name.empty() ? _identifier : _name))
            {
                addComponentImpl(std::move(comp), true);
            }
        }
    }
}

void Node::deserialize(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& basePath,
    draw::Engine& engine, SceneLoadProgress* progress)
{
    deserialize(jsonData, basePath, progress);
    loadResources(engine, progress);
}

std::shared_ptr<draw::DrawableCache> Node::drawableCacheContext() const
{
    return _drawableCacheContext ? _drawableCacheContext : _parent ? _parent->drawableCacheContext() : nullptr;
}


void Node::setDrawableCacheContext(std::shared_ptr<draw::DrawableCache> cache)
{
    _drawableCacheContext = std::move(cache);
}


void Node::retainDrawableCacheContext(std::shared_ptr<draw::DrawableCache> cache)
{
    if (cache && cache != drawableCacheContext() &&
        std::find(_retainedDrawableCaches.begin(), _retainedDrawableCaches.end(), cache) == _retainedDrawableCaches.end())
    {
        _retainedDrawableCaches.push_back(std::move(cache));
    }
}


const std::vector<std::shared_ptr<draw::DrawableCache>>& Node::retainedDrawableCacheContexts() const noexcept
{
    return _retainedDrawableCaches;
}


void Node::loadResources(draw::Engine& engine, SceneLoadProgress* progress)
{
    if (auto* prefab = dynamic_cast<db::detail::PrefabRoot*>(this); prefab && prefab->pending)
    {
        std::string error;
        if (!prefab->realize(engine, drawableCacheContext(), error, progress))
        {
            bg2e_log_warning << "Cannot realize prefab " << name() << ": " << error << bg2e_log_end;
        }
        return;
    }
    if (!drawableCacheContext() || !drawableCacheContext()->active())
    {
        setDrawableCacheContext(engine.createDrawableCache());
    }
    if (auto* owner = scene())
    {
        // First pass covers all declarations in the owning scene, including
        // later siblings. Only then may any component realize text or geometry.
        owner->prepareTextFonts();
    }
    for (const auto& entry : _components)
    {
        entry.second->loadResources(engine, progress);
    }
    for (const auto& child : _children)
    {
        child->loadResources(engine, progress);
    }
}

std::shared_ptr<json::JsonNode> Node::serializeReferences(const std::filesystem::path& basePath,
                                                SceneSaveProgress* progress)
{
    // Fire callback before serializing this node
    if (progress && progress->callback)
    {
        progress->callback(_name, progress->saved, progress->total);
    }
    if (progress)
    {
        ++progress->saved;
    }

    using namespace bg2e::json;
    auto result = JSON(JsonObject{});
    auto& obj = result->objectValue();

    obj["type"] = JSON("Node");
    obj["id"] = JSON(identifier());
    obj["name"] = JSON(name());
    obj["enabled"] = JSON(enabled());
    obj["steady"] = JSON(steady());

    // Serialize components (unchanged)
    auto components = JSON(JsonList());
    for (auto& comp : _components)
    {
        if (comp.second->ignoreSerialization())
        {
            continue;
        }
        auto compData = comp.second->serializeReferences(basePath);
        if (!compData || !json::ObjectReader(compData).isValid())
        {
            if (comp.second->typeName() == "DrawableInstance" || comp.second->typeName() == "PrimitiveDrawable")
            {
                bg2e_log_warning << "Cannot preserve drawable data in node " << _name << bg2e_log_end;
                return nullptr;
            }
            if (comp.second->typeName() == "Text" || comp.second->typeName() == "TextFonts")
            {
                bg2e_log_warning << "Cannot preserve editable text/font data in node " << _name << bg2e_log_end;
                return nullptr;
            }
            bg2e_log_warning << "Skipping empty component serialization for " << comp.second->typeName()
                << " in node " << _name << bg2e_log_end;
            continue;
        }
        components->listValue().push_back(compData);
    }
    obj["components"] = components;

    // Serialize children — forward the same progress pointer
    auto children = JSON(JsonList());
    for (auto& child : _children)
    {
        auto childData = child->serializeReferences(basePath, progress);
        if (!childData)
        {
            return nullptr;
        }
        children->listValue().push_back(childData);
    }
    obj["children"] = children;

    return result;
}

void Node::sortComponents() const
{
    if (_componentsOrderDirty)
    {
        std::erase_if(_orderedComponents, [&](const auto& component)
        {
            const auto* value = component.get();
            auto found = _components.find(typeid(*value).name());
            return found == _components.end() || found->second != component;
        });
        for (const auto& entry : _components)
        {
            if (std::find(_orderedComponents.begin(), _orderedComponents.end(), entry.second) == _orderedComponents.end())
            {
                _orderedComponents.push_back(entry.second);
            }
        }
        std::stable_sort(
            _orderedComponents.begin(),
            _orderedComponents.end(),
            [](const auto& a, const auto& b)
            {
                return a->priority() > b->priority();
            });
        _componentsOrderDirty = false;
    }
}

}
