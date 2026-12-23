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

#include "SceneWorkspace.hpp"

#include <bg2e/ui/Button.hpp>
#include <bg2e/ui/Text.hpp>
#include <bg2e/ui/Layout.hpp>
#include <bg2e/ui/Value.hpp>
#include <bg2e/ui/Numeric.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/ui/ReflectionWidget.hpp>
#include <bg2e/reflection/Registry.hpp>
#include <typeinfo>
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/PolarTransformController.hpp>
#include <bg2e/scene/FixedScaleTransformController.hpp>
#include <bg2e/scene/ChainJoint.hpp>

namespace bg2e_composer::workspaces::scene {

namespace {

struct PrimitiveDraft {
    std::weak_ptr<bg2e::scene::PrimitiveDrawableComponent> target;
    bg2e::scene::PrimitiveParameters parameters;
};

void drawPrimitive(bg2e::ui::EditSession& session, bg2e::scene::PrimitiveDrawableComponent& primitive)
{
    using namespace bg2e;
    using Type = bg2e::scene::PrimitiveType;
    ui::Text::separator("Procedural Primitive");
    const auto key = "primitive:" + std::to_string(reinterpret_cast<uintptr_t>(&primitive));
    auto draft = std::any_cast<PrimitiveDraft>(session.value(key, PrimitiveDraft{
        std::static_pointer_cast<bg2e::scene::PrimitiveDrawableComponent>(primitive.shared_from_this()),
        primitive.parameters()}));
    auto& p = draft.parameters;
    bool changed = false;
    const auto interaction = ui::EditInteraction::draw([&]
    {
        auto type = static_cast<uint32_t>(p.type);
        if (ui::Value::comboBox("Primitive type", {"Cube", "Plane", "Sphere", "Cone", "Cylinder", "Torus"}, type))
        {
            p.type = static_cast<Type>(type);
            changed = true;
        }
        const auto dimension = [&](const char* label, float& value)
        {
            changed = ui::Numeric::drag(label, &value, 0.01f) || changed;
        };
        const auto divisions = [&](const char* label, uint32_t& value)
        {
            changed = ui::Numeric::drag(label, &value) || changed;
        };
        if (p.type == Type::Cube || p.type == Type::Plane)
        {
            dimension("Width", p.width);
            dimension("Depth", p.depth);
        }
        if (p.type == Type::Sphere || p.type == Type::Cylinder || p.type == Type::Cone)
        {
            dimension("Radius", p.radius);
        }
        if (p.type == Type::Cube || p.type == Type::Cylinder || p.type == Type::Cone)
        {
            dimension("Height", p.height);
        }
        if (p.type == Type::Cylinder || p.type == Type::Cone)
        {
            divisions("Slices", p.slices);
        }
        if (p.type == Type::Sphere)
        {
            divisions("Longitudes", p.longitudes);
            divisions("Latitudes", p.latitudes);
        }
        if (p.type == Type::Torus)
        {
            dimension("Major radius", p.majorRadius);
            dimension("Minor radius", p.minorRadius);
            divisions("Major segments", p.majorSegments);
            divisions("Minor segments", p.minorSegments);
        }
        changed = ui::Button::checkBox("Invert faces", &p.invertFaces) || changed;
    });
    if (!bg2e::scene::PrimitiveDrawableComponent::valid(p))
    {
        ui::Text::text("Check positive dimensions, segment counts and torus radii.");
    }
    session.submit(key, std::move(draft), changed, interaction);
    for (uint32_t i = 0; i < primitive.submeshesCount(); ++i)
    {
        if (primitive.effectiveMaterial(i).indirectTextureMode() !=
            bg2e::base::MaterialAttributes::IndirectTextureMode::AmbientOcclusion)
        {
            ui::Text::text("Bake the lightmap again after changing the shape.");
            break;
        }
    }
    if (const auto mesh = primitive.geometry())
    {
        ui::Text::text(std::to_string(primitive.submeshesCount()) + " submeshes, " +
            std::to_string(mesh->indices.size() / 3) + " triangles");
    }
}

}

void SceneWorkspace::drawSceneEditor(const std::shared_ptr<AppDelegate>& delegate)
{
    _inspector.draw(delegate, [this, &delegate](auto* target)
    {
        drawNodeEditor(delegate, target);
    });
}

void SceneWorkspace::drawNodeEditor(const std::shared_ptr<AppDelegate>& delegate, bg2e::scene::Node* target)
{
    using namespace bg2e;
    const auto* document = delegate->document();
    const auto weak = _delegate;
    const auto node = std::weak_ptr<bg2e::scene::Node>(target->shared_from_this());
    if (!_nodeEdit || _nodeEditNode.lock().get() != target || _nodeEditGeneration != document->generation)
    {
        if (_nodeEdit)
        {
            _nodeEdit->cancel();
        }
        _nodeEditNode = target->shared_from_this();
        _nodeEditGeneration = document->generation;
        _nodeEdit = std::make_unique<ui::EditSession>(
            [weak, node, generation = document->generation](ui::EditPhase phase, uint64_t, const auto&, const std::any& value)
            {
                auto owner = weak.lock();
                if (phase == ui::EditPhase::Cancel)
                {
                    return true; // Only a transient UI draft exists until Commit.
                }
                auto target = node.lock();
                if (!owner || !target || !owner->document() || owner->document()->generation != generation ||
                    (!owner->stage()->contains(target.get()) && target != owner->stage()->fillLightNode()))
                {
                    return false;
                }
                if (phase == ui::EditPhase::Begin && owner->document()->commands->history().transactionActive())
                {
                    return false;
                }
                if (phase == ui::EditPhase::Commit)
                {
                    try
                    {
                        if (const auto* draft = std::any_cast<PrimitiveDraft>(&value))
                        {
                            auto primitive = draft->target.lock();
                            return primitive && primitive->ownerNode() == target.get() &&
                                owner->editPrimitive(primitive, draft->parameters);
                        }
                        return owner->renameNode(node, std::any_cast<const std::string&>(value)).accepted();
                    }
                    catch (...)
                    {
                        return false;
                    }
                }
                return true;
            });
        _nodeEdit->beginFrame();
    }
    auto name = std::any_cast<std::string>(_nodeEdit->value("name", target->name()));
    bool nameChanged = false;
    const auto nameState = ui::EditInteraction::draw([&]
    {
        if (name.size() <= size_t(std::numeric_limits<int>::max() - 256))
        {
            const auto capacity = std::max(size_t(200), name.size() + 256);
            nameChanged = ui::Value::text("Node name", name, static_cast<int>(capacity));
        }
        else
        {
            ui::Text::text("Node name is too long to edit");
        }
    });
    _nodeEdit->submit("name", std::move(name), nameChanged, nameState);
    auto enabled = target->enabled();
    if (ui::Button::checkBox("Enabled", &enabled))
    {
        delegate->setNodeEnabled(target->shared_from_this(), enabled);
    }
    _inspector.components.setNode(target);
    if (delegate->stage()->contains(target))
    {
        _inspector.components.setValidationRoot(document->root);
        auto* scene = target->scene();
        if (scene && target->camera())
        {
            bool available = target->camera()->projection() != nullptr;
            for (auto* current = target; current && available; current = current->parent())
            {
                available = current->enabled();
            }
            if (delegate->stage()->camera() == target->camera())
            {
                ui::Text::text("Main camera");
            }
            else if (ui::Button::button("Set as main camera", false, !available))
            {
                delegate->setSceneChoice(node, SceneChoice::MainCamera);
            }
        }
        if (scene && target->getComponent<bg2e::scene::PlayerControllerComponent>())
        {
            const bool automatic = !scene->hasPlayerSelection();
            auto* selected = automatic ? nullptr : scene->mainPlayer();
            if (automatic)
            {
                ui::Text::text("Automatic selection requires one enabled player");
            }
            else if (!selected)
            {
                ui::Text::text("No initial player");
            }
            if (selected && selected->ownerNode() == target)
            {
                ui::Text::text("Main player");
            }
            else if (ui::Button::button("Set as main player"))
            {
                delegate->setSceneChoice(node, SceneChoice::MainPlayer);
            }
            if ((automatic || selected) && ui::Button::button("Start without a player"))
            {
                delegate->setSceneChoice({}, SceneChoice::NoPlayer);
            }
        }
    }
    else
    {
        _inspector.components.setValidationRoot({});
    }
    _inspector.components.onAddRequested([weak, node](const std::string& typeName)
    {
        if (auto owner = weak.lock())
        {
            owner->addSceneComponent(node, typeName);
        }
    });
    _inspector.components.onRemoveRequested([weak, node](auto component)
    {
        if (auto owner = weak.lock())
        {
            owner->editComponent(node, component, {});
        }
    });
    _inspector.components.onIssueFixRequested([weak, node](auto command)
    {
        if (auto owner = weak.lock())
        {
            owner->fixSceneComponent(node, std::move(command));
        }
    });
    _inspector.components.onDrawComponent({});
    _componentInspectorDrawn = true;
    _inspector.components.draw();
    if (auto* primitive = target->getComponent<bg2e::scene::PrimitiveDrawableComponent>())
    {
        drawPrimitive(*_nodeEdit, *primitive);
    }
    drawTextEditors(delegate, *target);
    _projectTools.draw(delegate, *target);
}


}
