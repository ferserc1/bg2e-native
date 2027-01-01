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

#include <bg2e/scene/UIInteractionComponent.hpp>
#include <bg2e/scene/PrimitiveDrawableComponent.hpp>
#include <bg2e/scene/ComponentEditing.hpp>
#include "EditingRegistration.hpp"
#include "../reflection/ResolveProperty.hpp"

#include <bg2e/base/Color.hpp>
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <bg2e/manipulation/SelectableComponent.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/ChainJoint.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/FixedScaleTransformController.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/LightComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/PolarTransformController.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/scene/UserInterfaceComponent.hpp>
#include <bg2e/scene/TextFontComponent.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <bg2e/scene/TriggerComponent.hpp>

#include <bg2e/scene/Scene.hpp>

#include <utility>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <unordered_set>

namespace bg2e::scene::editing {

using reflection::PropertyType;

bool detail::Registration::valid(const reflection::TypeInfo& metadata)
{
    std::unordered_set<std::string> names;
    for (const auto& field : metadata.properties)
    {
        if (field.name.empty() || !names.insert(field.name).second)
        {
            return false;
        }
        if (field.type < PropertyType::Bool || field.type > PropertyType::BitMask)
        {
            return false;
        }
        if (field.type == PropertyType::Object)
        {
            if (!field.objectGetter || field.objectTypeName.empty() || field.setter || field.getter)
            {
                return false;
            }
        }
        else if (field.type == PropertyType::PolymorphicObject)
        {
            if (!field.polymorphicObjectGetter || !field.polymorphicTypeKey ||
                field.polymorphicBaseTypeName.empty() || field.getter || field.setter)
            {
                return false;
            }
        }
        else if (!field.getter || field.objectMutableGetter || field.polymorphicObjectMutableGetter ||
            (field.type == PropertyType::Enum && field.setter && field.metadata.enumOptions.empty()) ||
            (field.type == PropertyType::Resource && field.metadata.resourceValueType != PropertyType::String &&
                field.metadata.resourceValueType != PropertyType::Path))
        {
            return false;
        }
    }
    names.clear();
    for (const auto& action : metadata.actions)
    {
        if (action.name.empty() || !action.invoke || !names.insert(action.name).second)
        {
            return false;
        }
    }
    return true;
}

void detail::Registration::bind(const std::string& name, const std::type_info& concreteType)
{
    auto& factory = ComponentFactoryRegistry::get()._registry.at(name);
    auto& types = reflection::TypeRegistry::get();
    if (!factory.owner || types._owners.at(name) != factory.owner)
    {
        throw std::logic_error("Mismatched component and reflection owners for " + name);
    }
    factory.editableMetadata = types._registry.at(name);
    factory.editableClass = &concreteType;
}

const reflection::TypeInfo* detail::Registration::find(const std::string& name,
    const std::type_info* concreteType)
{
    const auto& factories = ComponentFactoryRegistry::get()._registry;
    const auto it = factories.find(name);
    if (it == factories.end() || !it->second.editableClass)
    {
        return nullptr;
    }
    // Removing and registering metadata again must not inherit the original opt-in.
    const auto metadata = it->second.editableMetadata.lock();
    if (!metadata || reflection::TypeRegistry::get().type(name) != metadata.get() ||
        (concreteType && *it->second.editableClass != *concreteType))
    {
        return nullptr;
    }
    return metadata.get();
}

const reflection::TypeInfo* editableType(const std::string& type)
{
    return detail::Registration::find(type);
}

bool isEditableComponent(const std::string& type)
{
    return editableType(type) != nullptr;
}

bool supportsComponent(const Component& component)
{
    const auto& type = typeid(component);
    if (detail::Registration::find(component.typeName(), &type))
    {
        return true;
    }
    return type == typeid(TransformComponent) || type == typeid(DrawableComponent) || type == typeid(DrawableInstanceComponent) ||
        type == typeid(UserInterfaceComponent) || type == typeid(PrimitiveDrawableComponent) ||
        type == typeid(TextComponent) || type == typeid(TextFontComponent) ||
        type == typeid(UIInteractionComponent) ||
        type == typeid(TriggerComponent) || type == typeid(ColliderComponent) || type == typeid(RigidBodyComponent) ||
        type == typeid(CharacterControllerComponent) || type == typeid(PlayerControllerComponent) ||
        type == typeid(FirstPersonControllerComponent) ||
        type == typeid(PhysicsDomainComponent) || type == typeid(CameraComponent) || type == typeid(LightComponent) ||
        type == typeid(EnvironmentCaptureComponent) || type == typeid(EnvironmentComponent) || type == typeid(OrbitCameraComponent) ||
        type == typeid(PolarTransformControllerComponent) || type == typeid(FixedScaleTransformControllerComponent) ||
        type == typeid(InputChainJointComponent) || type == typeid(OutputChainJointComponent) ||
        type == typeid(bg2e::manipulation::SelectableComponent) || type == typeid(bg2e::manipulation::GizmoComponent);
}

namespace {

template<class Vector>
bool finiteVector(const Vector& value)
{
    for (int i = 0; i < value.length(); ++i)
    {
        if (!std::isfinite(value[i]))
        {
            return false;
        }
    }
    return true;
}

bool validValue(const reflection::PropertyInfo& field, const std::any& value)
{
    switch (field.type)
    {
    case PropertyType::Bool:
        return value.type() == typeid(bool);
    case PropertyType::Int:
        return value.type() == typeid(int32_t);
    case PropertyType::UInt:
    case PropertyType::BitMask:
        return value.type() == typeid(uint32_t);
    case PropertyType::Float:
        return value.type() == typeid(float) && std::isfinite(std::any_cast<float>(value));
    case PropertyType::Double:
        return value.type() == typeid(double) && std::isfinite(std::any_cast<double>(value));
    case PropertyType::String:
        return value.type() == typeid(std::string);
    case PropertyType::Enum:
    {
        const auto* key = std::any_cast<int64_t>(&value);
        return key && std::any_of(field.metadata.enumOptions.begin(), field.metadata.enumOptions.end(),
            [key](const auto& option)
            {
                return option.second == *key;
            });
    }
    case PropertyType::Vec2:
        return value.type() == typeid(glm::vec2) && finiteVector(std::any_cast<const glm::vec2&>(value));
    case PropertyType::Vec3:
        return value.type() == typeid(glm::vec3) && finiteVector(std::any_cast<const glm::vec3&>(value));
    case PropertyType::Vec4:
        return value.type() == typeid(glm::vec4) && finiteVector(std::any_cast<const glm::vec4&>(value));
    case PropertyType::Mat4:
    {
        const auto* matrix = std::any_cast<glm::mat4>(&value);
        return matrix && finiteVector((*matrix)[0]) && finiteVector((*matrix)[1]) &&
            finiteVector((*matrix)[2]) && finiteVector((*matrix)[3]);
    }
    case PropertyType::Color:
    {
        const auto* color = std::any_cast<base::Color>(&value);
        return color && std::isfinite(color->r) && std::isfinite(color->g) &&
            std::isfinite(color->b) && std::isfinite(color->a);
    }
    case PropertyType::Path:
        return value.type() == typeid(std::filesystem::path);
    default:
        return false;
    }
}

std::optional<std::string> specializedEdit(Component& component, const PropertyEdit& edit)
{
    if ((dynamic_cast<DrawableRenderComponent*>(&component) && !dynamic_cast<UserInterfaceComponent*>(&component)) ||
        edit.type == PropertyType::Resource ||
        edit.type == PropertyType::Object || edit.type == PropertyType::PolymorphicObject ||
        (edit.type == PropertyType::Path && !dynamic_cast<EnvironmentCaptureComponent*>(&component)))
    {
        return "requires a specialized editor";
    }
    if (dynamic_cast<EnvironmentComponent*>(&component))
    {
        const auto& key = edit.path.front().property;
        if (edit.path.size() != 1 || (key != "skyboxBlur" && key != "skyboxVisible" &&
            key != "skyHorizonColor" && key != "skyZenithColor" && key != "groundColor"))
        {
            return "requires the environment resource editor";
        }
    }
    if (auto* camera = dynamic_cast<CameraComponent*>(&component))
    {
        const auto* projection = camera->projection();
        if (!projection || (typeid(*projection) != typeid(math::PerspectiveProjection) &&
            typeid(*projection) != typeid(math::OpticalProjection) &&
            typeid(*projection) != typeid(math::OrthographicProjection)))
        {
            return "unsupported camera projection";
        }
    }
    if (dynamic_cast<TransformComponent*>(&component))
    {
        auto* node = component.ownerNode();
        if (!node || node->getComponent<OrbitCameraComponent>() ||
            node->getComponent<PolarTransformControllerComponent>() ||
            node->getComponent<FixedScaleTransformControllerComponent>())
        {
            return "transform is detached or controlled";
        }
        for (const auto& entry : node->components())
        {
            const auto& other = *entry.second;
            if (!supportsComponent(other) && typeid(other) != typeid(GeometryBuilderComponent))
            {
                return "unsupported transform sibling " + other.typeName();
            }
        }
    }
    return std::nullopt;
}

struct Access {
    const reflection::PropertyInfo* field = nullptr;
    void* owner = nullptr;
    std::any current;
};

std::optional<std::string> inspect(Component& component, const PropertyEdit& edit, Access& access)
{
    const auto name = component.typeName();
    if (edit.path.empty())
    {
        return name + ": missing property path";
    }
    const auto label = name + "." + edit.path.back().property + ": ";
    if (!supportsComponent(component))
    {
        return label + "component is not registered for reversible editing";
    }
    if (auto reason = specializedEdit(component, edit))
    {
        return label + *reason;
    }
    const auto* info = reflection::TypeRegistry::get().type(name);
    if (!info)
    {
        return label + "missing reflection metadata";
    }
    try
    {
        void* owner = nullptr;
        std::string diagnostic;
        const auto* field = reflection::detail::resolveProperty(
            dynamic_cast<void*>(&component), *info, edit.path, owner, &diagnostic);
        if (!field)
        {
            return label + diagnostic;
        }
        if (!field->getter || !field->setter)
        {
            return label + "missing reversible accessors";
        }
        if (field->type != edit.type)
        {
            return label + "declared property type changed";
        }
        auto current = field->getter(owner);
        if (!validValue(*field, current))
        {
            return label + "current value cannot be restored";
        }
        if (current.type() != edit.proposed.type())
        {
            return label + "proposed value has the wrong storage type";
        }
        if (!validValue(*field, edit.proposed))
        {
            return label + (field->type == PropertyType::Enum ? "unknown enum option" : "non-finite value");
        }
        access = {field, owner, std::move(current)};
    }
    catch (const std::exception& error)
    {
        return label + error.what();
    }
    catch (...)
    {
        return label + "property access failed";
    }
    return std::nullopt;
}

bool equalScalar(const std::any& a, const std::any& b)
{
    if (a.type() != b.type())
    {
        return false;
    }
    if (!a.has_value())
    {
        return true;
    }
    if (a.type() == typeid(bool))
    {
        return std::any_cast<const bool&>(a) == std::any_cast<const bool&>(b);
    }
    if (a.type() == typeid(int32_t))
    {
        return std::any_cast<const int32_t&>(a) == std::any_cast<const int32_t&>(b);
    }
    if (a.type() == typeid(uint32_t))
    {
        return std::any_cast<const uint32_t&>(a) == std::any_cast<const uint32_t&>(b);
    }
    if (a.type() == typeid(int64_t))
    {
        return std::any_cast<const int64_t&>(a) == std::any_cast<const int64_t&>(b);
    }
    if (a.type() == typeid(float))
    {
        return std::any_cast<const float&>(a) == std::any_cast<const float&>(b);
    }
    if (a.type() == typeid(double))
    {
        return std::any_cast<const double&>(a) == std::any_cast<const double&>(b);
    }
    if (a.type() == typeid(std::filesystem::path))
    {
        return std::any_cast<const std::filesystem::path&>(a) == std::any_cast<const std::filesystem::path&>(b);
    }
    if (a.type() == typeid(std::string))
    {
        return std::any_cast<const std::string&>(a) == std::any_cast<const std::string&>(b);
    }
    if (a.type() == typeid(glm::vec2))
    {
        return std::any_cast<const glm::vec2&>(a) == std::any_cast<const glm::vec2&>(b);
    }
    if (a.type() == typeid(glm::vec3))
    {
        return std::any_cast<const glm::vec3&>(a) == std::any_cast<const glm::vec3&>(b);
    }
    if (a.type() == typeid(glm::vec4))
    {
        return std::any_cast<const glm::vec4&>(a) == std::any_cast<const glm::vec4&>(b);
    }
    if (a.type() == typeid(glm::mat4))
    {
        return std::any_cast<const glm::mat4&>(a) == std::any_cast<const glm::mat4&>(b);
    }
    if (const auto* value = std::any_cast<bg2e::base::Color>(&a))
    {
        const auto& other = std::any_cast<const bg2e::base::Color&>(b);
        return value->r == other.r && value->g == other.g && value->b == other.b && value->a == other.a;
    }
    return false;
}

using namespace bg2e::app;

class PropertyTransaction final : public CommandTransaction {
  public:
    PropertyTransaction(std::weak_ptr<Component> target, PropertyEdit edit)
        : _target(std::move(target)), _edit(std::move(edit))
    {
        if (auto component = _target.lock(); component && component->ownerNode())
        {
            _node = component->ownerNode()->weak_from_this();
        }
    }

    const CommandInfo& info() const noexcept override
    {
        return _info;
    }

    CommandResult begin() noexcept override
    {
        try
        {
            auto target = _target.lock();
            auto node = _node.lock();
            Access access;
            if (_started || !attached(target, node) || inspect(*target, _edit, access))
            {
                return {CommandStatus::Rejected, "Stale or unsupported property"};
            }
            _before = std::move(access.current);
            _after = _before;
            _started = true;
            return {};
        }
        catch (...)
        {
            return {CommandStatus::Rejected, "Cannot capture property"};
        }
    }

    CommandResult execute() noexcept override
    {
        auto result = begin();
        return result.accepted() ? apply(_edit, Mode::Preview) : result;
    }

    CommandResult update(const std::any& value) noexcept override
    {
        const auto* edit = std::any_cast<PropertyEdit>(&value);
        if (!edit || edit->type != _edit.type || !std::equal(edit->path.begin(), edit->path.end(),
            _edit.path.begin(), _edit.path.end(), [](const auto& a, const auto& b)
            {
                return a.ownerType == b.ownerType && a.property == b.property &&
                    a.subtypeKey == b.subtypeKey && a.subtypeObject == b.subtypeObject;
            }))
        {
            return {CommandStatus::Rejected, "Property path or type changed"};
        }
        return apply(*edit, Mode::Preview);
    }

    bool changed() const noexcept override
    {
        return _changed;
    }

    CommandResult undo() noexcept override
    {
        return replay(Mode::Undo);
    }

    CommandResult redo() noexcept override
    {
        return replay(Mode::Redo);
    }

  private:
    enum class Mode { Preview, Undo, Redo };

    CommandInfo _info{"Edit component property", "component.property"};
    std::weak_ptr<Component> _target;
    std::weak_ptr<Node> _node;
    PropertyEdit _edit;
    std::any _before, _after;
    bool _started = false;
    bool _changed = false;
    bool _undone = false;

    static bool attached(const std::shared_ptr<Component>& target, const std::shared_ptr<Node>& node)
    {
        if (!node || !target || target->ownerNode() != node.get() ||
            (node->scene() && node->scene()->isSimulating()))
        {
            return false;
        }
        const auto& members = node->components();
        return std::any_of(members.begin(), members.end(), [&](const auto& member)
        {
            return member.second == target;
        });
    }

    CommandResult replay(Mode mode) noexcept
    {
        try
        {
            return apply({_edit.path, _edit.type, mode == Mode::Undo ? _before : _after}, mode);
        }
        catch (...)
        {
            return {CommandStatus::Rejected, "Cannot prepare property replay"};
        }
    }

    CommandResult apply(const PropertyEdit& edit, Mode mode) noexcept
    {
        auto target = _target.lock();
        auto node = _node.lock();
        Access access;
        // A setter can invalidate a nested owner. Never dereference a saved
        // subobject again until the registered path resolves to it.
        const auto stillBound = [&]()
        {
            if (!attached(target, node) || !supportsComponent(*target))
            {
                return false;
            }
            const auto* info = reflection::TypeRegistry::get().type(target->typeName());
            void* owner = nullptr;
            return info && reflection::detail::resolveProperty(dynamic_cast<void*>(target.get()),
                *info, edit.path, owner) == access.field && owner == access.owner;
        };
        bool writing = false;
        try
        {
            if (!_started || _undone != (mode == Mode::Redo) || !attached(target, node) ||
                inspect(*target, edit, access) || !equalScalar(access.current, _undone ? _before : _after))
            {
                return {CommandStatus::Rejected, "Stale property or invalid value"};
            }
            if (mode == Mode::Preview && equalScalar(access.current, edit.proposed))
            {
                return {};
            }
            writing = true;
            access.field->setter(access.owner, edit.proposed);
            if (!stillBound())
            {
                return {CommandStatus::Faulted, "Property setter invalidated its owner"};
            }
            auto actual = access.field->getter(access.owner);
            if (!validValue(*access.field, actual) ||
                (mode != Mode::Preview && !equalScalar(actual, edit.proposed)))
            {
                throw std::runtime_error("Property did not round-trip");
            }
            if (mode == Mode::Preview)
            {
                if (equalScalar(actual, access.current))
                {
                    return {};
                }
                _changed = !equalScalar(actual, _before);
                _after = std::move(actual);
            }
            _undone = mode == Mode::Undo;
            return {CommandStatus::Applied, {}};
        }
        catch (...)
        {
            if (!writing)
            {
                return {CommandStatus::Rejected, "Cannot resolve property"};
            }
            try
            {
                if (!stillBound())
                {
                    return {CommandStatus::Faulted, "Cannot recover a detached property owner"};
                }
                access.field->setter(access.owner, access.current);
                if (stillBound() && equalScalar(access.field->getter(access.owner), access.current))
                {
                    return {CommandStatus::Failed, "Property write failed and was restored"};
                }
            }
            catch (...)
            {
                // A failed compensation invalidates history even if the setter threw.
            }
            return {CommandStatus::Faulted, "Cannot restore property after failed write"};
        }
    }
};

}

std::optional<std::string> validateProperty(Component& component, const PropertyEdit& edit)
{
    Access access;
    return inspect(component, edit, access);
}

std::unique_ptr<app::CommandTransaction> editProperty(std::weak_ptr<Component> target, PropertyEdit edit)
{
    return std::make_unique<PropertyTransaction>(std::move(target), std::move(edit));
}

}
