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
#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
#include "ComponentCommands.hpp"
#include <bg2e/scene/ComponentEditing.hpp>

#include <bg2e/reflection/Registry.hpp>
#include <bg2e/scene/PolarTransformController.hpp>
#include <bg2e/scene/FixedScaleTransformController.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <algorithm>
#include <stdexcept>
#include <typeinfo>

namespace bg2e_composer::command::component {
using namespace bg2e::app;
using Component = bg2e::scene::Component;
namespace {
const bg2e::reflection::PropertyInfo& resolve(Component& component, const bg2e::ui::ReflectionEditIntent& intent, void*& owner)
{
    const auto* type = bg2e::reflection::TypeRegistry::get().type(component.typeName());
    const auto* property = type ? bg2e::ui::ReflectionWidget::resolveProperty(dynamic_cast<void*>(&component), *type, intent.path, owner) : nullptr;
    if (!property || !property->getter || !property->setter || property->type != intent.type)
    {
        throw std::invalid_argument("Reflected property path or storage type changed");
    }
    return *property;
}

bool projectionEdit(const bg2e::ui::ReflectionEditIntent& intent)
{
    return intent.type == bg2e::reflection::PropertyType::PolymorphicObject &&
        intent.path.size() == 1 && intent.path.front().property == "projection";
}

bg2e::scene::editing::PropertyEdit propertyEdit(const bg2e::ui::ReflectionEditIntent& intent)
{
    bg2e::scene::editing::PropertyEdit edit{{}, intent.type, intent.proposed};
    for (const auto& segment : intent.path)
    {
        edit.path.push_back({segment.ownerType, segment.property, segment.subtypeKey, segment.subtypeObject});
    }
    return edit;
}

void refreshTools(bg2e::scene::Node& node)
{
    if (auto gizmo = node.getComponent<bg2e::manipulation::GizmoComponent>())
    {
        gizmo->synchronizeResources();
    }
}
}

EditMembership::EditMembership(std::shared_ptr<StageScene> stage,
    std::shared_ptr<bg2e::manipulation::SelectionManager> selection,
    std::weak_ptr<bg2e::scene::Node> node, std::shared_ptr<Component> original, std::shared_ptr<Component> replacement)
    : _stage(stage), _selection(selection), _node(std::move(node))
{
    if (replacement && std::dynamic_pointer_cast<bg2e::scene::PrimitiveDrawableComponent>(original))
    {
        _info.name = std::dynamic_pointer_cast<bg2e::scene::DrawableComponent>(replacement) ?
            "Convert to Drawable" : "Change primitive type";
    }
    _membership = bg2e::scene::editing::editMembership(_node, original, replacement);
    if (original)
    {
        _original = stage->retainForCommand(original);
    }
    if (replacement)
    {
        _replacement = stage->retainForCommand(replacement);
    }
}

const CommandInfo& EditMembership::info() const noexcept
{
    return _info;
}

void EditMembership::recover(bool forward)
{
    const auto result = forward ? _membership->redo() : _membership->undo();
    if (result.status != CommandStatus::Applied)
    {
        throw std::logic_error("Cannot compensate component membership");
    }
    refreshTools(*_node.lock());
}

CommandResult EditMembership::execute() noexcept
{
    auto stage = _stage.lock();
    auto node = _node.lock();
    auto selection = _selection.lock();
    bool publishing = false;
    try
    {
        if (!stage || !node || !selection || (!stage->contains(node.get()) && node != stage->fillLightNode()))
        {
            return {CommandStatus::Rejected, "Component owner is stale"};
        }
        for (const auto& retained : {_original, _replacement})
        {
            if (retained)
            {
                retained->refreshResources();
            }
        }
        _beforeState = stage->editingState();
        _beforeSelection = selection->captureSelection();
        const auto result = _membership->execute();
        if (result.status != CommandStatus::Applied)
        {
            return result;
        }
        publishing = true;
        refreshTools(*node);
        stage->validateEditingGraph(false);
        stage->refreshCamera(true);
        _afterState = stage->editingState();
        auto nextSelection = _beforeSelection;
        if (_original && _replacement &&
            std::dynamic_pointer_cast<bg2e::scene::PrimitiveDrawableComponent>(_original->component))
        {
            auto* next = node->drawableRender();
            for (auto& item : nextSelection.items)
            {
                if (item.node.lock() == node && item.drawable.lock() == _original->component &&
                    next && item.submesh < next->submeshesCount())
                {
                    item = bg2e::manipulation::SelectionItem::forRenderable(*node, *next, item.submesh);
                }
            }
            std::erase_if(nextSelection.items, [&](const auto& item)
            {
                return item.node.lock() == node && item.drawable.lock() == _original->component;
            });
        }
        selection->restoreSelection(nextSelection, [stage](auto* item)
        {
            return stage->contains(item) || item == stage->fillLightNode().get();
        });
        _afterSelection = selection->captureSelection();
        _captured = true;
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        if (publishing)
        {
            try
            {
                recover(false);
                stage->restoreEditingState(_beforeState);
                selection->restoreSelection(_beforeSelection, [stage](auto* item)
                {
                    return stage->contains(item) || item == stage->fillLightNode().get();
                });
            }
            catch (...)
            {
                return {CommandStatus::Faulted, "Component membership recovery failed"};
            }
        }
        return {CommandStatus::Failed, "Component membership edit rejected"};
    }
}

CommandResult EditMembership::restore(bool forward) noexcept
{
    auto stage = _stage.lock();
    auto node = _node.lock();
    auto selection = _selection.lock();
    if (!_captured || !stage || !node || !selection || (!stage->contains(node.get()) && node != stage->fillLightNode()))
    {
        return {CommandStatus::Rejected, "Component snapshot is stale"};
    }
    const auto result = forward ? _membership->redo() : _membership->undo();
    if (result.status != CommandStatus::Applied)
    {
        return result;
    }
    try
    {
        refreshTools(*node);
        stage->validateEditingGraph(false);
        stage->restoreEditingState(forward ? _afterState : _beforeState);
        selection->restoreSelection(forward ? _afterSelection : _beforeSelection,
            [stage](auto* item)
            {
                return stage->contains(item) || item == stage->fillLightNode().get();
            });
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        try
        {
            recover(!forward);
            stage->restoreEditingState(forward ? _beforeState : _afterState);
            selection->restoreSelection(forward ? _beforeSelection : _afterSelection,
                [stage](auto* item)
                {
                    return stage->contains(item) || item == stage->fillLightNode().get();
                });
        }
        catch (...)
        {
            return {CommandStatus::Faulted, "Component membership replay recovery failed"};
        }
        return {CommandStatus::Failed, "Could not restore component membership"};
    }
}

CommandResult EditMembership::undo() noexcept
{
    return restore(false);
}

CommandResult EditMembership::redo() noexcept
{
    return restore(true);
}

FixSceneComponentCommand::FixSceneComponentCommand(std::shared_ptr<StageScene> stage,
    std::weak_ptr<bg2e::scene::Node> inspectedNode, std::unique_ptr<Command> command)
    : _stage(std::move(stage)), _node(std::move(inspectedNode)), _command(std::move(command))
{
    if (!_command || !_command->info().undoable)
    {
        throw std::invalid_argument("A component fix requires an undoable command");
    }
}

const CommandInfo& FixSceneComponentCommand::info() const noexcept
{
    return _command->info();
}

CommandResult FixSceneComponentCommand::execute() noexcept
{
    return apply(0);
}

CommandResult FixSceneComponentCommand::undo() noexcept
{
    return apply(1);
}

CommandResult FixSceneComponentCommand::redo() noexcept
{
    return apply(2);
}

CommandResult FixSceneComponentCommand::apply(int operation) noexcept
{
    auto stage = _stage.lock();
    auto node = _node.lock();
    if (!stage || !node || (!stage->contains(node.get()) && node != stage->fillLightNode()) ||
        (operation != 0 && !_captured))
    {
        return {CommandStatus::Rejected, "Component issue target is stale"};
    }
    bool applied = false;
    StageScene::EditingState recovery;
    try
    {
        recovery = stage->editingState();
        if (operation == 0)
        {
            _beforeState = recovery;
        }
        auto result = operation == 0 ? _command->execute() :
            operation == 1 ? _command->undo() : _command->redo();
        if (result.status != CommandStatus::Applied)
        {
            return result;
        }
        applied = true;
        stage->validateEditingGraph(false);
        refreshTools(*node);
        if (operation == 0)
        {
            stage->refreshCamera(true);
            _afterState = stage->editingState();
            _captured = true;
        }
        else
        {
            stage->restoreEditingState(operation == 1 ? _beforeState : _afterState);
        }
        return result;
    }
    catch (...)
    {
        if (applied)
        {
            const auto restored = operation == 1 ? _command->redo() : _command->undo();
            if (restored.status != CommandStatus::Applied)
            {
                return {CommandStatus::Faulted, "Component fix recovery failed"};
            }
            try
            {
                stage->restoreEditingState(recovery);
                refreshTools(*node);
            }
            catch (...)
            {
                return {CommandStatus::Faulted, "Component fix editor recovery failed"};
            }
        }
        return {CommandStatus::Failed, "Component fix rejected by the editor"};
    }
}

bool supportedProperty(Component& component, const bg2e::ui::ReflectionEditIntent& intent)
{
    using namespace bg2e::scene;
    try
    {
        if (!projectionEdit(intent))
        {
            return !bg2e::scene::editing::validateProperty(component, propertyEdit(intent));
        }
        auto* camera = dynamic_cast<CameraComponent*>(&component);
        const auto* projection = camera ? camera->projection() : nullptr;
        const auto* key = std::any_cast<std::string>(&intent.proposed);
        return projection && supportedComponent(component) && intent.path.front().ownerType == component.typeName() &&
            (typeid(*projection) == typeid(bg2e::math::PerspectiveProjection) ||
             typeid(*projection) == typeid(bg2e::math::OpticalProjection) ||
             typeid(*projection) == typeid(bg2e::math::OrthographicProjection)) &&
            key && (*key == "PerspectiveProjection" || *key == "OpticalProjection" || *key == "OrthographicProjection");
    }
    catch (...)
    {
        return false;
    }
}

EditProperty::EditProperty(std::weak_ptr<StageScene> stage, std::weak_ptr<Component> component,
    bg2e::ui::ReflectionEditIntent intent, Action action, std::function<void()> effects)
    : _stage(std::move(stage)), _target(std::move(component)), _intent(std::move(intent)), _action(action),
      _effects(std::move(effects))
{
    auto target = _target.lock();
    if (_action == Action::Property && !projectionEdit(_intent) &&
        !dynamic_cast<bg2e::scene::TransformComponent*>(target.get()))
    {
        _property = bg2e::scene::editing::editProperty(_target, propertyEdit(_intent));
    }
}

const CommandInfo& EditProperty::info() const noexcept
{
    return _info;
}

bool EditProperty::equal(const Value& a, const Value& b)
{
    return a.matrix ? b.matrix && *a.matrix == *b.matrix :
        a.pose ? b.pose && a.pose->rotation == b.pose->rotation && a.pose->center == b.pose->center &&
            a.pose->distance == b.pose->distance :
        a.projection == b.projection;
}


CommandResult EditProperty::begin() noexcept
{
    try
    {
        auto stage = _stage.lock();
        auto target = _target.lock();
        if (!stage || !target || (!stage->contains(target->ownerNode()) && target->ownerNode() != stage->fillLightNode().get()) ||
            _action != Action::Property || !supportedProperty(*target, _intent))
        {
            return {CommandStatus::Rejected, "Property interaction target is stale or unsupported"};
        }
        if (_property)
        {
            const auto result = _property->begin();
            if (!result.accepted())
            {
                return result;
            }
        }
        else
        {
            _before = capture(*target);
            _after = _before;
        }
        _beforeState = stage->editingState();
        _afterState = _beforeState;
        _captured = true;
        return {};
    }
    catch (...)
    {
        return {CommandStatus::Rejected, "Cannot capture property interaction"};
    }
}

CommandResult EditProperty::update(const std::any& value) noexcept
{
    try
    {
        if (!_captured)
        {
            return {CommandStatus::Rejected, "Property interaction has not begun"};
        }
        const auto& intent = std::any_cast<const bg2e::ui::ReflectionEditIntent&>(value);
        if (_property)
        {
            auto stage = _stage.lock();
            auto target = _target.lock();
            if (!stage || !target || (!stage->contains(target->ownerNode()) &&
                target->ownerNode() != stage->fillLightNode().get()))
            {
                return {CommandStatus::Rejected, "Property target left the document"};
            }
            // Only keep the previous preview until stage validation and UI effects succeed.
            auto previous = propertyEdit(_intent);
            void* owner = nullptr;
            const auto& field = resolve(*target, _intent, owner);
            previous.proposed = field.getter(owner);
            auto state = stage->editingState();
            const auto result = _property->update(propertyEdit(intent));
            if (result.status != CommandStatus::Applied)
            {
                return result;
            }
            try
            {
                stage->validateEditingGraph(false);
                stage->refreshCamera(true);
                if (_effects)
                {
                    _effects();
                }
                _afterState = stage->editingState();
                _changed = _property->changed();
                return result;
            }
            catch (...)
            {
                try
                {
                    if (!_property->update(previous).accepted())
                    {
                        return {CommandStatus::Faulted, "Property preview recovery failed"};
                    }
                    stage->restoreEditingState(state);
                    if (_effects)
                    {
                        _effects();
                    }
                }
                catch (...)
                {
                    return {CommandStatus::Faulted, "Property effects recovery failed"};
                }
                return {CommandStatus::Failed, "Property preview restored"};
            }
        }
        if (intent.path.size() != _intent.path.size() || intent.type != _intent.type ||
            intent.proposed.type() != _intent.proposed.type())
        {
            return {CommandStatus::Rejected, "Property interaction changed path or type"};
        }
        for (size_t i = 0; i < intent.path.size(); ++i)
        {
            const auto& a = intent.path[i];
            const auto& b = _intent.path[i];
            if (a.ownerType != b.ownerType || a.property != b.property || a.subtypeKey != b.subtypeKey || a.subtypeObject != b.subtypeObject)
            {
                return {CommandStatus::Rejected, "Property interaction changed path"};
            }
        }
        if (_before.matrix && intent.path.size() == 1 && intent.path.front().property == "scale")
        {
            // EditSession retains the draft. Applying zero would erase a rotated
            // basis vector before the user finishes typing a decimal scale.
            const auto* scale = std::any_cast<glm::vec3>(&intent.proposed);
            if (scale && (scale->x == 0 || scale->y == 0 || scale->z == 0))
            {
                return {CommandStatus::NoOp, "Keeping the last valid scale"};
            }
        }
        EditProperty preview(_stage, _target, intent);
        const auto result = preview.execute();
        if (result.status != CommandStatus::Applied)
        {
            return result;
        }
        try
        {
            if (_effects)
            {
                _effects();
            }
        }
        catch (...)
        {
            const auto restored = preview.undo();
            if (!restored.accepted())
            {
                return {CommandStatus::Faulted, "Property preview recovery failed"};
            }
            try
            {
                _effects();
            }
            catch (...)
            {
                return {CommandStatus::Faulted, "Property preview effects recovery failed"};
            }
            return {CommandStatus::Failed, "Property preview restored"};
        }
        _after = std::move(preview._after);
        _afterState = std::move(preview._afterState);
        _changed = !equal(_before, _after);
        return result;
    }
    catch (...)
    {
        return {CommandStatus::Rejected, "Property preview preparation failed"};
    }
}


bool EditProperty::changed() const noexcept
{
    return _changed;
}


EditProperty::Value EditProperty::capture(Component& component) const
{
    using namespace bg2e::scene;
    Value value;
    if (auto* transform = dynamic_cast<TransformComponent*>(&component))
    {
        value.matrix = transform->matrix();
    }
    if (_action == Action::ResetProjection || projectionEdit(_intent))
    {
        value.projection = static_cast<CameraComponent&>(component).camera().projectionResource();
    }
    else if (_action == Action::ResetOrbit)
    {
        auto& orbit = static_cast<OrbitCameraComponent&>(component);
        value.pose = Pose{orbit.rotation(), orbit.center(), orbit.distance()};
    }
    return value;
}

void EditProperty::write(Component& component, const Value& value) const
{
    using namespace bg2e::scene;
    if (value.matrix)
    {
        static_cast<TransformComponent&>(component).setMatrix(*value.matrix);
    }
    else if (value.projection)
    {
        static_cast<CameraComponent&>(component).setProjection(value.projection);
    }
    else if (value.pose)
    {
        auto& orbit = static_cast<OrbitCameraComponent&>(component);
        orbit.setRotation(value.pose->rotation);
        orbit.setCenter(value.pose->center);
        orbit.setDistance(value.pose->distance);
    }
}

void EditProperty::propose(Component& component) const
{
    using namespace bg2e::scene;
    if (_action == Action::TransformIdentity)
    {
        static_cast<TransformComponent&>(component).setIdentity();
    }
    else if (_action == Action::ResetOrbit)
    {
        static_cast<OrbitCameraComponent&>(component).reset();
    }
    else if (_action == Action::ResetProjection || projectionEdit(_intent))
    {
        const auto key = _action == Action::ResetProjection ? "PerspectiveProjection" : std::any_cast<std::string>(_intent.proposed);
        std::shared_ptr<bg2e::math::Projection> replacement;
        if (key == "PerspectiveProjection")
        {
            replacement = std::make_shared<bg2e::math::PerspectiveProjection>();
        }
        else if (key == "OpticalProjection")
        {
            replacement = std::make_shared<bg2e::math::OpticalProjection>();
        }
        else if (key == "OrthographicProjection")
        {
            replacement = std::make_shared<bg2e::math::OrthographicProjection>();
        }
        else
        {
            throw std::invalid_argument("Projection subtype requires a dedicated adapter");
        }
        auto& camera = static_cast<CameraComponent&>(component);
        replacement->setNear(camera.projection()->near());
        replacement->setFar(camera.projection()->far());
        replacement->setViewport(camera.projection()->viewport());
        camera.setProjection(std::move(replacement));
    }
    else
    {
        void* owner = nullptr;
        resolve(component, _intent, owner).setter(owner, _intent.proposed);
    }
}

CommandResult EditProperty::execute() noexcept
{
    if (_property)
    {
        try
        {
            const auto result = begin();
            return result.accepted() ? update(_intent) : result;
        }
        catch (...)
        {
            return {CommandStatus::Rejected, "Cannot prepare property edit"};
        }
    }
    auto stage = _stage.lock();
    auto target = _target.lock();
    if (!stage || !target || (!stage->contains(target->ownerNode()) && target->ownerNode() != stage->fillLightNode().get()) || !supportedComponent(*target) ||
        (_action == Action::Property && !supportedProperty(*target, _intent)))
    {
        return {CommandStatus::Rejected, "This property/action requires a reversible editor adapter"};
    }
    if ((_action == Action::TransformIdentity && !dynamic_cast<bg2e::scene::TransformComponent*>(target.get())) ||
        (_action == Action::ResetProjection && !dynamic_cast<bg2e::scene::CameraComponent*>(target.get())) ||
        (_action == Action::ResetOrbit && !dynamic_cast<bg2e::scene::OrbitCameraComponent*>(target.get())))
    {
        return {CommandStatus::Rejected, "Action adapter does not match the component type"};
    }
    if (_action == Action::TransformIdentity)
    {
        auto* node = target->ownerNode();
        if (node->getComponent<bg2e::scene::OrbitCameraComponent>() ||
            node->getComponent<bg2e::scene::PolarTransformControllerComponent>() ||
            node->getComponent<bg2e::scene::FixedScaleTransformControllerComponent>())
        {
            return {CommandStatus::Rejected, "A controller owns this evaluated transform"};
        }
    }
    if (_action == Action::ResetProjection)
    {
        bg2e::ui::ReflectionEditIntent request;
        request.path.push_back({target->typeName(), "projection", {}, false});
        request.type = bg2e::reflection::PropertyType::PolymorphicObject;
        request.proposed = std::string("PerspectiveProjection");
        if (!supportedProperty(*target, request))
        {
            return {CommandStatus::Rejected, "Projection reset requires a supported projection instance"};
        }
    }
    bool writing = false;
    try
    {
        _beforeState = stage->editingState();
        _before = capture(*target);
        writing = true;
        propose(*target);
        stage->validateEditingGraph(false);
        stage->refreshCamera(true);
        _after = capture(*target);
        _afterState = stage->editingState();
        const bool same = equal(_before, _after);
        if (same)
        {
            write(*target, _before);
            stage->restoreEditingState(_beforeState);
            return {CommandStatus::NoOp, {}};
        }
        _captured = true;
        _changed = true;
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        if (writing)
        {
            try
            {
                write(*target, _before);
                stage->restoreEditingState(_beforeState);
            }
            catch (...)
            {
                return {CommandStatus::Faulted, "Property recovery failed"};
            }
        }
        return {CommandStatus::Failed, "Property violates the editor contract or scene constraints"};
    }
}

CommandResult EditProperty::restore(bool forward) noexcept
{
    auto stage = _stage.lock();
    auto target = _target.lock();
    if (!_captured || !stage || !target || (!stage->contains(target->ownerNode()) && target->ownerNode() != stage->fillLightNode().get()))
    {
        return {CommandStatus::Rejected, "Property target is stale"};
    }
    Value recovery;
    StageScene::EditingState recoveryState;
    bool writing = false;
    try
    {
        recoveryState = stage->editingState();
        if (_property)
        {
            const auto result = forward ? _property->redo() : _property->undo();
            if (!result.accepted())
            {
                return result;
            }
            writing = true;
        }
        else
        {
            recovery = capture(*target);
            writing = true;
            write(*target, forward ? _after : _before);
        }
        stage->validateEditingGraph(false);
        stage->restoreEditingState(forward ? _afterState : _beforeState);
        if (_effects)
        {
            _effects();
        }
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        if (writing)
        {
            try
            {
                if (_property)
                {
                    const auto result = forward ? _property->undo() : _property->redo();
                    if (!result.accepted())
                    {
                        return {CommandStatus::Faulted, "Property replay compensation failed"};
                    }
                }
                else
                {
                    write(*target, recovery);
                }
                stage->restoreEditingState(recoveryState);
                if (_effects)
                {
                    _effects();
                }
            }
            catch (...)
            {
                return {CommandStatus::Faulted, "Property replay recovery failed"};
            }
        }
        return {CommandStatus::Failed, "Could not restore property"};
    }
}

CommandResult EditProperty::undo() noexcept
{
    return restore(false);
}

CommandResult EditProperty::redo() noexcept
{
    return restore(true);
}

}
