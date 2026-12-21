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

#include <AxisRotateComponent.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/reflection/Builder.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace application {

AxisRotateComponent::Axis AxisRotateComponent::axis() const
{
    return _axis;
}

void AxisRotateComponent::setAxis(Axis value)
{
    _axis = value == Axis::X || value == Axis::Z ? value : Axis::Y;
}

float AxisRotateComponent::angularSpeed() const
{
    return _angularSpeed;
}

void AxisRotateComponent::setAngularSpeed(float value)
{
    _angularSpeed = std::isfinite(value) ? value : 0.0f;
}

float AxisRotateComponent::frequency() const
{
    return _frequency;
}

void AxisRotateComponent::setFrequency(float value)
{
    _frequency = std::isfinite(value) ? std::max(0.0f, value) : 0.0f;
}

float AxisRotateComponent::amplitude() const
{
    return _amplitude;
}

void AxisRotateComponent::setAmplitude(float value)
{
    _amplitude = std::isfinite(value) ? std::max(0.0f, value) : 0.0f;
}

std::shared_ptr<bg2e::scene::Component> AxisRotateComponent::clone() const
{
    auto copy = std::make_shared<AxisRotateComponent>();
    copy->_axis = _axis;
    copy->_angularSpeed = _angularSpeed;
    copy->_frequency = _frequency;
    copy->_amplitude = _amplitude;
    copy->setPriority(priority());
    copy->setIgnoreSerialization(ignoreSerialization());
    return copy;
}

std::shared_ptr<bg2e::json::JsonNode> AxisRotateComponent::serialize(
    const std::filesystem::path& path)
{
    using bg2e::json::JSON;
    auto data = Component::serialize(path);
    auto& fields = data->objectValue();
    fields["axis"] = JSON(static_cast<int>(_axis));
    fields["angularSpeed"] = JSON(_angularSpeed);
    fields["frequency"] = JSON(_frequency);
    fields["amplitude"] = JSON(_amplitude);
    return data;
}

std::shared_ptr<bg2e::json::JsonNode> AxisRotateComponent::serializeReferences(
    const std::filesystem::path& path)
{
    return serialize(path);
}

void AxisRotateComponent::deserialize(std::shared_ptr<bg2e::json::JsonNode> data,
    const std::filesystem::path&)
{
    deserializeCommon(data);
    bg2e::json::ObjectReader reader(data);
    setAxis(static_cast<Axis>(reader.getInteger<int>("axis").value_or(1)));
    setAngularSpeed(reader.getNumber("angularSpeed").value_or(90.0f));
    setFrequency(reader.getNumber("frequency").value_or(1.0f));
    setAmplitude(reader.getNumber("amplitude").value_or(0.5f));
}

void AxisRotateComponent::collectDependencyIssues(
    const bg2e::scene::ComponentValidationContext& context,
    std::vector<bg2e::scene::ComponentIssue>& issues) const
{
    for (const auto& component : context.node.orderedComponents())
    {
        if (dynamic_cast<const bg2e::scene::TransformComponent*>(component.get()))
        {
            return;
        }
    }
    issues.push_back({"application.axisRotate.transformMissing",
        bg2e::scene::ComponentIssueSeverity::Error,
        "Axis Rotate needs a local pose to animate.",
        "Add a Transform to this node.", {}});
}

void AxisRotateComponent::simulationStarted()
{
    restore();
}

void AxisRotateComponent::simulationUpdate(float delta)
{
    advance(delta);
}

void AxisRotateComponent::simulationStopped() noexcept
{
    restore();
}

void AxisRotateComponent::willRemoveFromNode(bg2e::scene::Node*)
{
    restore();
}

void AxisRotateComponent::restore() noexcept
{
    if (auto target = _target.lock())
    {
        if (ownerNode() && target->ownerNode() == ownerNode())
        {
            auto* transform = static_cast<bg2e::scene::TransformComponent*>(target.get());
            transform->setMatrix(_base);
        }
    }
    _target.reset();
}

void AxisRotateComponent::advance(float delta)
{
    auto* node = ownerNode();
    auto* transform = node ? node->transform() : nullptr;
    if (!transform)
    {
        _target.reset();
        return;
    }
    if (_target.lock().get() != transform)
    {
        _target = transform->weak_from_this();
        _base = transform->matrix();
        _angle = 0.0f;
        _phase = 0.0f;
    }

    constexpr float turn = 2.0f * std::numbers::pi_v<float>;
    _angle = std::fmod(_angle + glm::radians(_angularSpeed) * delta, turn);
    _phase = std::fmod(_phase + turn * _frequency * delta, turn);

    glm::vec3 direction(0.0f);
    direction[static_cast<int>(_axis)] = 1.0f;
    // Rotate around the original center and measure travel in parent coordinates.
    auto linear = _base;
    linear[3] = glm::vec4(0, 0, 0, 1);
    auto pose = glm::rotate(glm::mat4(1.0f), _angle, direction) * linear;
    const auto offset = direction * (_amplitude * std::sin(_phase));
    pose[3] = _base[3] + glm::vec4(offset, 0.0f);
    transform->setMatrix(pose);
}

void registerAxisRotate(bg2e::plugin::ComponentRegistrar& registrar)
{
    using T = AxisRotateComponent;
    bg2e::reflection::TypeInfoBuilder<T> type(T::staticTypeName());
    type.displayName("Axis Rotate");
    type.property("axis", &T::axis, &T::setAxis)
        .displayName("Axis")
        .enumValue("X", T::Axis::X)
        .enumValue("Y", T::Axis::Y)
        .enumValue("Z", T::Axis::Z);
    type.property("angularSpeed", &T::angularSpeed, &T::setAngularSpeed)
        .displayName("Rotation speed (deg/s)");
    type.property("frequency", &T::frequency, &T::setFrequency)
        .displayName("Oscillation frequency (Hz)").min(0.0);
    type.property("amplitude", &T::amplitude, &T::setAmplitude)
        .displayName("Oscillation amplitude (scene units)").min(0.0);
    if (registrar.registerEditableComponent<T>(type.build()) == bg2e::plugin::ComponentRegistrar::Result::Registered)
    {
        // Only numeric settings are serialized. No file paths need to be protected.
        registrar.declareNoFileDependencies(T::staticTypeName());
    }
}

} // namespace application
