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

#include "AppDelegate.hpp"
#include "command/scene/StructureCommands.hpp"
#include "command/component/ComponentCommands.hpp"

#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <iterator>
#include <stdexcept>
#include <bg2e/app/CompositeCommand.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/app/MessageBox.hpp>
#include <bg2e/scene/TextFontComponent.hpp>

namespace bg2e_composer {
namespace {
void configurePlayer(bg2e::scene::Node& player)
{
    using namespace bg2e::scene;
    player.transform()->setTranslation(0.0f, 0.05f, 3.0f);
    player.addComponent(std::make_shared<CharacterControllerComponent>());
    player.addComponent(std::make_shared<FirstPersonControllerComponent>());

    // Keep the node origin at the feet and the camera at eye level.
    ColliderComponent::Settings capsule;
    capsule.kind = ColliderComponent::Kind::Capsule;
    capsule.height = 1.8f;
    capsule.radius = 0.3f;
    capsule.offset = {0.0f, capsule.height * 0.5f, 0.0f};
    auto collider = std::make_shared<ColliderComponent>();
    collider->setSettings(capsule);
    player.addComponent(collider);

    auto eyes = std::make_shared<Node>("Camera");
    eyes->addComponent(TransformComponent::makeTranslated(0.0f, 1.6f, 0.0f));
    auto camera = std::make_shared<CameraComponent>();
    camera->setProjection(std::make_shared<bg2e::math::PerspectiveProjection>());
    eyes->addComponent(camera);
    player.addChild(eyes);
}

std::vector<std::shared_ptr<bg2e::scene::Node>> lockTargets(const std::vector<std::weak_ptr<bg2e::scene::Node>>& targets)
{
    std::vector<std::shared_ptr<bg2e::scene::Node>> result;
    for (const auto& weak : targets)
    {
        auto node = weak.lock();
        if (!node)
        {
            throw std::invalid_argument("A selected scene branch expired");
        }
        result.push_back(std::move(node));
    }
    return result;
}
}

void AppDelegate::duplicateSelection()
{
    const auto targets = selectedSceneBranches();
    queueSceneCommand([this, targets]() -> std::unique_ptr<bg2e::app::Command>
    {
        auto originals = lockTargets(targets);
        if (originals.empty())
        {
            return {};
        }
        // Preserve each original's parent, including mixed-parent selections,
        // in one composite command/history entry.
        std::vector<std::unique_ptr<bg2e::app::Command>> children;
        for (const auto& original : originals)
        {
            bool nested = false;
            for (auto* ancestor = original->parent(); ancestor; ancestor = ancestor->parent())
            {
                for (const auto& other : originals)
                {
                    nested = nested || ancestor == other.get();
                }
            }
            if (nested)
            {
                continue;
            }
            if (!_stage->contains(original.get()) || original == document()->root || !original->parent())
            {
                throw std::invalid_argument("Select child branches to duplicate");
            }
            command::requireSupportedTree(original);
            auto copy = original->clone();
            try
            {
                copy->setName(original->name() + " copy");
                _stage->prepareCommandCandidate(copy);
                _stage->retainForCommand(copy);
            }
            catch (...)
            {
                _stage->discardCandidate(copy);
                throw;
            }
            children.push_back(std::make_unique<command::scene::EditNodes>(_stage, _selection,
                command::scene::NodeEdit::Insert, std::vector{copy}, original->parent()->shared_from_this(), "Duplicate node"));
        }
        return std::make_unique<bg2e::app::CompositeCommand>(bg2e::app::CommandInfo{"Duplicate selection", "scene.structure"}, std::move(children));
    });
}

void AppDelegate::removeSelection()
{
    const auto targets = selectedSceneBranches();
    queueSceneCommand([this, targets]
    {
        return std::make_unique<command::scene::EditNodes>(_stage, _selection,
            command::scene::NodeEdit::Remove, lockTargets(targets), std::weak_ptr<bg2e::scene::Node>{}, "Remove selection");
    });
}

void AppDelegate::reparentNode(std::weak_ptr<bg2e::scene::Node> node, std::weak_ptr<bg2e::scene::Node> parent)
{
    queueSceneCommand([this, node, parent]
    {
        return std::make_unique<command::scene::EditNodes>(_stage, _selection,
            command::scene::NodeEdit::Reparent, lockTargets({node}), parent, "Reparent node");
    });
}

void AppDelegate::addSceneItem(unsigned kind)
{
    static constexpr const char* names[] = {
        "Group", "Camera", "Light", "Environment", "Text", "Physics Domain", "Player", "Box Collider"
    };
    if (!document() || kind >= std::size(names))
    {
        return;
    }
    auto* selected = _selection->selectedNode();
    const auto parent = std::weak_ptr<bg2e::scene::Node>(selected ? selected->shared_from_this() : document()->root);
    queueSceneCommand([this, parent, kind]() -> std::unique_ptr<bg2e::app::Command>
    {
        using namespace bg2e::scene;
        auto child = std::make_shared<Node>(names[kind]);
        child->addComponent(std::make_shared<TransformComponent>());
        if (kind == scene_item::Camera)
        {
            auto camera = std::make_shared<CameraComponent>();
            camera->setProjection(_stage->camera()->projection()->clone());
            child->addComponent(camera);
        }
        else if (kind == scene_item::Light)
        {
            child->addComponent(std::make_shared<LightComponent>());
        }
        else if (kind == scene_item::Environment)
        {
            child->addComponent(std::make_shared<EnvironmentComponent>());
        }
        else if (kind == scene_item::Text)
        {
            auto text = std::make_shared<TextComponent>();
            text->text().setContent("Hello World");
            child->addComponent(text);
        }
        else if (kind == scene_item::PhysicsDomain)
        {
            child->addComponent(std::make_shared<PhysicsDomainComponent>());
        }
        else if (kind == scene_item::Player)
        {
            configurePlayer(*child);
        }
        else if (kind == scene_item::BoxCollider)
        {
            child->addComponent(std::make_shared<ColliderComponent>());
        }
        try
        {
            _stage->prepareCommandCandidate(child);
            auto destination = parent.lock();
            if (!destination)
            {
                throw std::invalid_argument("The insertion parent expired");
            }
            if (kind != scene_item::PhysicsDomain && kind != scene_item::Player)
            {
                _stage->placeNewNode(*child, *destination);
            }
            _stage->retainForCommand(child);
        }
        catch (...)
        {
            _stage->discardCandidate(child);
            throw;
        }
        return std::make_unique<command::scene::EditNodes>(_stage, _selection,
            command::scene::NodeEdit::Insert, std::vector{child}, parent, kind == scene_item::Text ? "Create text" : "Create scene node",
            std::shared_ptr<Node>{}, kind == scene_item::Text);
    });
}

void AppDelegate::addPrimitive(unsigned kind)
{
    if (!document() || kind > 5)
    {
        return;
    }
    auto* selected = _selection->selectedNode();
    const auto parent = std::weak_ptr<bg2e::scene::Node>(selected ? selected->shared_from_this() : document()->root);
    queueSceneCommand([this, parent, kind]
    {
        auto child = _stage->createPrimitive(kind);
        try
        {
            _stage->prepareCommandCandidate(child);
            auto destination = parent.lock();
            if (!destination)
            {
                throw std::invalid_argument("The insertion parent expired");
            }
            _stage->placeNewNode(*child, *destination);
            _stage->retainForCommand(child);
        }
        catch (...)
        {
            _stage->discardCandidate(child);
            throw;
        }
        return std::make_unique<command::scene::EditNodes>(_stage, _selection,
            command::scene::NodeEdit::Insert, std::vector{child}, parent, "Create primitive");
    });
}

void AppDelegate::editComponent(std::weak_ptr<bg2e::scene::Node> node,
    std::weak_ptr<bg2e::scene::Component> original, std::shared_ptr<bg2e::scene::Component> replacement)
{
    queueSceneCommand([this, node, original, replacement]
    {
        auto old = original.lock();
        if (!old)
        {
            throw std::invalid_argument("The component to edit expired");
        }
        if (replacement)
        {
            if (!command::supportedComponent(*replacement) || replacement->ownerNode())
            {
                throw std::invalid_argument("Component replacement requires a supported detached instance");
            }
            if (auto drawable = std::dynamic_pointer_cast<bg2e::scene::DrawableComponent>(replacement); drawable && drawable->drawable())
            {
                bool aliases = false;
                const auto inspect = [&](const auto& self, const std::shared_ptr<bg2e::scene::Node>& current) -> void
                {
                    auto* live = current->drawableRender();
                    aliases = aliases || (live && live->geometry() &&
                        (live->geometryIdentity().get() == drawable->drawable().get() || live->geometry() == drawable->drawable()->mesh()));
                    for (const auto& child : current->children())
                    {
                        self(self, child);
                    }
                };
                inspect(inspect, document()->root);
                if (aliases)
                {
                    const auto assigned = drawable->setDrawable(drawable->drawable()->clone());
                    if (!assigned.ok())
                    {
                        throw std::runtime_error(assigned.message);
                    }
                }
            }
            auto lease = _stage->retainForCommand(replacement);
            if (lease.use_count() != 2)
            {
                throw std::invalid_argument("Replacement resources are already retained by history");
            }
            replacement->loadResources(*_engine);
            lease->refreshBudget();
        }
        return std::make_unique<command::component::EditMembership>(_stage, _selection, node, old, replacement);
    });
}

void AppDelegate::fixSceneComponent(std::weak_ptr<bg2e::scene::Node> node,
    std::unique_ptr<bg2e::app::Command> action)
{
    auto holder = std::make_shared<std::unique_ptr<bg2e::app::Command>>(std::move(action));
    queueSceneCommand([this, node, holder]() -> std::unique_ptr<bg2e::app::Command>
    {
        return std::make_unique<command::component::FixSceneComponentCommand>(_stage, node, std::move(*holder));
    }, {.lightmapSources = true, .renderHistories = true, .sceneReferences = true, .tools = true});
}

void AppDelegate::addSceneComponent(std::weak_ptr<bg2e::scene::Node> node, const std::string& typeName)
{
    // Do not preflight compatibility or block conflicting additions here.
    // For example, Text explains a Drawable overlap in its own inspector UI.
    queueSceneCommand([this, node, typeName]() -> std::unique_ptr<bg2e::app::Command>
    {
        auto& registry = bg2e::scene::ComponentFactoryRegistry::get();
        if (registry.owner(typeName) != 0)
        {
            throw std::invalid_argument("Plugin components need a retained-resource restoration adapter");
        }
        auto component = std::shared_ptr<bg2e::scene::Component>(registry.createDefault(typeName));
        if (!component || !command::supportedComponent(*component) || component->typeName() != typeName || component->ownerNode())
        {
            throw std::invalid_argument("The component needs a supported reversible editor adapter");
        }
        if (auto instance = std::dynamic_pointer_cast<bg2e::scene::DrawableInstanceComponent>(component);
            instance && !instance->resourceHandle().valid())
        {
            bg2e::app::MessageBox::showError("Drawable instance", "Open Window > Drawable Instances, select a resident resource and choose Create instance.");
            return std::unique_ptr<bg2e::app::Command>{};
        }
        if (auto text = std::dynamic_pointer_cast<bg2e::scene::TextComponent>(component))
        {
            text->text().setContent("Hello World");
        }
        if (auto camera = std::dynamic_pointer_cast<bg2e::scene::CameraComponent>(component); camera && !camera->projection())
        {
            camera->setProjection(_stage->camera()->projection()->clone());
        }
        auto lease = _stage->retainForCommand(component);
        component->loadResources(*_engine);
        lease->refreshBudget();
        return std::make_unique<command::component::EditMembership>(_stage, _selection, node, nullptr, component);
    });
}

}
