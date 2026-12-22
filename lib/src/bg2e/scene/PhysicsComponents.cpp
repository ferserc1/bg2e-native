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

#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/TriggerComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/reflection/Registration.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace bg2e::scene {
namespace {

using Collider = ColliderComponent;
using Body = RigidBodyComponent;
constexpr std::array kinds{"Box", "Sphere", "Capsule", "Cylinder", "ConvexHull", "TriangleMesh"};
constexpr std::array jumpKeys{"Space", "E", "J"};
constexpr std::array modes{"Dynamic", "Kinematic"};
constexpr std::array motionQualities{"Discrete", "LinearCast"};

bool finiteVector(const glm::vec3& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

// Fixed-width hexadecimal words preserve float bits and uint32 indices
// through JsonNode's float-only number representation on every platform.
void appendWord(std::string& output, uint32_t word)
{
    constexpr char digits[] = "0123456789abcdef";
    for (int shift = 28; shift >= 0; shift -= 4)
    {
        output.push_back(digits[(word >> shift) & 15]);
    }
}

std::shared_ptr<const physics::TriangleMesh> readSurface(const json::ObjectReader& reader)
{
    const auto surface = reader.getObject("bakedSurface");
    if (!surface || surface->getInteger<int>("version") != 1)
    {
        throw std::invalid_argument("Unsupported baked collision surface");
    }
    const auto vertices = surface->getString("positions");
    const auto triangles = surface->getString("triangles");
    if (!vertices || !triangles || vertices->empty() || triangles->empty() ||
        vertices->size() % 24 || triangles->size() % 24)
    {
        throw std::invalid_argument("Incomplete baked collision surface");
    }
    const auto word = [](const char* start)
    {
        uint32_t value = 0;
        const auto [end, error] = std::from_chars(start, start + 8, value, 16);
        if (error != std::errc{} || end != start + 8)
        {
            throw std::invalid_argument("Malformed collision word");
        }
        return value;
    };
    auto result = std::make_shared<physics::TriangleMesh>();
    result->vertices.reserve(vertices->size() / 24);
    result->triangles.reserve(triangles->size() / 24);
    for (size_t i = 0; i < vertices->size(); i += 24)
    {
        const auto* p = vertices->data() + i;
        glm::vec3 point(std::bit_cast<float>(word(p)), std::bit_cast<float>(word(p + 8)),
            std::bit_cast<float>(word(p + 16)));
        if (!finiteVector(point))
        {
            throw std::invalid_argument("Non-finite baked position");
        }
        result->vertices.push_back(point);
    }
    for (size_t i = 0; i < triangles->size(); i += 24)
    {
        const auto* p = triangles->data() + i;
        glm::uvec3 indices(word(p), word(p + 8), word(p + 16));
        const auto& points = result->vertices;
        if (indices.x >= points.size() || indices.y >= points.size() || indices.z >= points.size())
        {
            throw std::invalid_argument("Baked collision index out of range");
        }
        const auto normal = glm::cross(points[indices.y] - points[indices.x], points[indices.z] - points[indices.x]);
        if (!finiteVector(normal) || !(glm::dot(normal, normal) > 0))
        {
            throw std::invalid_argument("Invalid baked collision triangle");
        }
        result->triangles.push_back(indices);
    }
    return result;
}

bool positive(float value)
{
    return std::isfinite(value) && value > 0;
}

bool unitInterval(float value)
{
    return value >= 0 && value <= 1;
}

void validateMaterial(float friction, float restitution)
{
    if (!std::isfinite(friction) || friction < 0 || !unitInterval(restitution))
    {
        throw std::invalid_argument("Friction must be non-negative and restitution must be between zero and one");
    }
}

template<class T>
T read(const json::ObjectReader& reader, const char* key, std::optional<T> value, T fallback)
{
    if (!value && reader.node()->objectValue().contains(key))
    {
        throw std::invalid_argument(std::string("Invalid physics property: ") + key);
    }
    return value.value_or(fallback);
}

uint32_t readMask(const json::ObjectReader& reader)
{
    const auto text = read(reader, "triggerMask", reader.getString("triggerMask"), std::string("ffffffff"));
    uint32_t mask = 0;
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, mask, 16);
    if (text.size() != 8 || result.ec != std::errc{} || result.ptr != end)
    {
        throw std::invalid_argument("Expected eight hexadecimal digits for triggerMask");
    }
    return mask;
}

std::string maskWord(uint32_t mask)
{
    std::string text;
    appendWord(text, mask);
    return text;
}

void validateVolume(const Collider::Settings& value)
{
    if (static_cast<size_t>(value.kind) >= kinds.size() || !positive(value.radius) ||
        !positive(value.height) || !positive(value.size.x) || !positive(value.size.y) ||
        !positive(value.size.z) || !finiteVector(value.offset) || !finiteVector(value.rotation))
    {
        throw std::invalid_argument("Collider dimensions must be positive and transforms must be finite");
    }
    if (value.kind == Collider::Kind::Capsule && value.height < 2 * value.radius)
    {
        throw std::invalid_argument("Capsule height must include both caps");
    }
}

template<class Enum, size_t N>
Enum choice(const json::ObjectReader& reader, const char* key, const std::array<const char*, N>& names)
{
    auto name = read(reader, key, reader.getString(key), std::string(names.front()));
    auto it = std::find(names.begin(), names.end(), name);
    if (it == names.end())
    {
        throw std::invalid_argument("Unknown physics option: " + name);
    }
    return static_cast<Enum>(it - names.begin());
}

// Each inspector write validates a complete candidate before publishing it.
// The existing reflection transaction can replay the previous scalar unchanged.
template<class ComponentType, class Settings, class Value>
auto field(reflection::TypeInfoBuilder<ComponentType>& type, const char* key, Value Settings::*member)
{
    return type.template accessor<Value>(key,
        [member](const ComponentType& component)
        {
            return component.settings().*member;
        },
        [member](ComponentType& component, Value value)
        {
            auto next = component.settings();
            next.*member = value;
            component.setSettings(next);
        });
}

reflection::TypeRegistration<CharacterControllerComponent> characterControllerRegistration(
    [](reflection::TypeInfoBuilder<CharacterControllerComponent>& type)
    {
        using S = CharacterControllerComponent::Settings;
        type.displayName("Character Controller");
        field(type, "maxSlopeDegrees", &S::maxSlopeDegrees).displayName("Maximum slope (degrees)").step(0.01);
        field(type, "stepHeight", &S::stepHeight).displayName("Step height (m)").step(0.01);
        field(type, "triggerMask", &S::triggerMask).displayName("Trigger layers").bitMask();
        field(type, "jumpSpeed", &S::jumpSpeed).displayName("Jump speed (m/s)").step(0.01);
    });

reflection::TypeRegistration<FirstPersonControllerComponent> firstPersonControllerRegistration(
    [](reflection::TypeInfoBuilder<FirstPersonControllerComponent>& type)
    {
        using S = FirstPersonControllerComponent::Settings;
        type.displayName("First Person Controller");
        field(type, "speed", &S::speed).displayName("Walk speed (m/s)").step(0.01);
        field(type, "sensitivity", &S::sensitivity).displayName("Mouse degrees per count").step(0.01);
        field(type, "pitchLimit", &S::pitchLimit).displayName("Pitch limit (degrees)").step(0.01);
        using Key = FirstPersonControllerComponent::JumpKey;
        field(type, "jumpKey", &S::jumpKey).displayName("Jump key")
            .enumValue("Space", Key::Space).enumValue("E", Key::E).enumValue("J", Key::J);
    });

reflection::TypeRegistration<Collider> colliderRegistration([](reflection::TypeInfoBuilder<Collider>& type)
{
    using S = Collider::Settings;
    using K = Collider::Kind;
    type.displayName("Collider");
    field(type, "kind", &S::kind).displayName("Shape")
        .enumValue("Box", K::Box).enumValue("Sphere", K::Sphere)
        .enumValue("Capsule", K::Capsule).enumValue("Cylinder", K::Cylinder)
        .enumValue("Convex hull", K::ConvexHull).enumValue("Triangle mesh", K::TriangleMesh)
        .tooltip("Hull and mesh use the drawable on this node. Triangle meshes require a static collider.");
    field(type, "size", &S::size).displayName("Full box size (m)");
    field(type, "radius", &S::radius).displayName("Radius (m)").step(0.01);
    field(type, "height", &S::height).displayName("Full height (m)").step(0.01)
        .tooltip("Y axis. Capsule height includes both caps.");
    field(type, "offset", &S::offset).displayName("Local offset (m)");
    field(type, "rotation", &S::rotation).displayName("Rotation XYZ (degrees)");
    field(type, "friction", &S::friction).displayName("Friction").category("Static colliders only");
    field(type, "restitution", &S::restitution).displayName("Restitution").slider().range(0, 1).category("Static colliders only");
});

reflection::TypeRegistration<TriggerComponent> triggerRegistration([](reflection::TypeInfoBuilder<TriggerComponent>& type)
{
    using S = TriggerComponent::Settings;
    using K = TriggerComponent::Kind;
    type.displayName("Trigger");
    field(type, "kind", &S::kind).displayName("Shape")
        .enumValue("Box", K::Box).enumValue("Sphere", K::Sphere)
        .enumValue("Capsule", K::Capsule).enumValue("Cylinder", K::Cylinder);
    field(type, "size", &S::size).displayName("Full box size (m)");
    field(type, "radius", &S::radius).displayName("Radius (m)").step(0.01);
    field(type, "height", &S::height).displayName("Full height (m)").step(0.01);
    field(type, "offset", &S::offset).displayName("Local offset (m)");
    field(type, "rotation", &S::rotation).displayName("Rotation XYZ (degrees)");
    field(type, "triggerMask", &S::triggerMask).displayName("Detected layers").bitMask();
});

reflection::TypeRegistration<Body> bodyRegistration([](reflection::TypeInfoBuilder<Body>& type)
{
    using S = Body::Settings;
    type.displayName("Rigid Body");
    field(type, "mode", &S::mode).displayName("Motion")
        .enumValue("Dynamic", Body::Mode::Dynamic).enumValue("Kinematic", Body::Mode::Kinematic);
    using Quality = physics::MotionQuality;
    field(type, "motionQuality", &S::motionQuality).displayName("Motion quality")
        .enumValue("Discrete", Quality::Discrete).enumValue("Linear Cast", Quality::LinearCast)
        .tooltip("Linear Cast enables continuous collision detection for dynamic bodies.");
    field(type, "useDensity", &S::useDensity).displayName("Use density instead of mass").checkbox();
    field(type, "mass", &S::mass).displayName("Mass (kg)");
    field(type, "density", &S::density).displayName("Density (kg/m³)");
    field(type, "friction", &S::friction).displayName("Friction").category("All collider parts");
    field(type, "restitution", &S::restitution).displayName("Restitution").slider().range(0, 1).category("All collider parts");
    field(type, "linearDamping", &S::linearDamping).displayName("Linear damping").range(0, 1);
    field(type, "angularDamping", &S::angularDamping).displayName("Angular damping").range(0, 1);
    field(type, "allowSleep", &S::allowSleep).displayName("Allow sleep").checkbox();
    field(type, "linearVelocity", &S::linearVelocity).displayName("Initial velocity (m/s)");
    field(type, "triggerMask", &S::triggerMask).displayName("Trigger layers").bitMask();
    field(type, "angularVelocity", &S::angularVelocity).displayName("Initial spin (rad/s)");
});

}

void CharacterControllerComponent::setDesiredVelocity(glm::vec2 velocity)
{
    if (!std::isfinite(velocity.x) || !std::isfinite(velocity.y))
    {
        throw std::invalid_argument("Invalid character velocity");
    }
    _intent.velocity = velocity;
}

void CharacterControllerComponent::jump()
{
    _intent.jump = true;
}

void CharacterControllerComponent::stop() noexcept
{
    _intent = {};
}

void CharacterControllerComponent::simulationStarted()
{
    stop();
    _state = {};
}

void CharacterControllerComponent::simulationStopped() noexcept
{
    stop();
    _state = {};
}

physics::CharacterIntent CharacterControllerComponent::consumeIntent()
{
    auto intent = _intent;
    _intent.jump = false;
    return intent;
}

void CharacterControllerComponent::publishState(const physics::CharacterState& state)
{
    _state = state;
    auto* transform = ownerNode()->transform();
    auto matrix = transform->matrix();
    matrix[3] = glm::vec4(glm::vec3(state.feet), 1);
    transform->setMatrix(matrix);
}

bool CharacterControllerComponent::isGrounded() const
{
    return _state.grounded;
}

glm::vec3 CharacterControllerComponent::velocity() const
{
    return _state.velocity;
}

void CharacterControllerComponent::setSettings(const Settings& value)
{
    if (!(value.maxSlopeDegrees > 0 && value.maxSlopeDegrees < 90) ||
        !std::isfinite(value.stepHeight) || value.stepHeight < 0 ||
        !std::isfinite(value.jumpSpeed) || value.jumpSpeed < 0)
    {
        throw std::invalid_argument("Invalid Character Controller settings");
    }
    _settings = value;
}

std::shared_ptr<Component> CharacterControllerComponent::clone() const
{
    auto copy = std::make_shared<CharacterControllerComponent>(*this);
    copy->_owner = nullptr;
    return copy;
}

void CharacterControllerComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    json::ObjectReader reader(data);
    if (!reader.isValid())
    {
        throw std::invalid_argument("Invalid CharacterController object");
    }
    Settings value;
    value.maxSlopeDegrees = read(reader, "maxSlopeDegrees", reader.getNumber("maxSlopeDegrees"), value.maxSlopeDegrees);
    value.stepHeight = read(reader, "stepHeight", reader.getNumber("stepHeight"), value.stepHeight);
    value.triggerMask = readMask(reader);
    value.jumpSpeed = read(reader, "jumpSpeed", reader.getNumber("jumpSpeed"), value.jumpSpeed);
    setSettings(value);
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> CharacterControllerComponent::serialize(const std::filesystem::path& base)
{
    auto data = Component::serialize(base);
    auto& obj = data->objectValue();
    obj["maxSlopeDegrees"] = json::JSON(_settings.maxSlopeDegrees);
    obj["stepHeight"] = json::JSON(_settings.stepHeight);
    obj["triggerMask"] = json::JSON(maskWord(_settings.triggerMask));
    obj["jumpSpeed"] = json::JSON(_settings.jumpSpeed);
    return data;
}

std::shared_ptr<json::JsonNode> CharacterControllerComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

BG2E_SCENE_REGISTER_COMPONENT(CharacterControllerComponent);

void FirstPersonControllerComponent::setSettings(const Settings& value)
{
    if (!positive(value.speed) || !positive(value.sensitivity) ||
        !(value.pitchLimit > 0 && value.pitchLimit < 90) ||
        static_cast<size_t>(value.jumpKey) >= jumpKeys.size())
    {
        throw std::invalid_argument("Invalid First Person Controller settings");
    }
    _settings = value;
}

std::shared_ptr<Component> FirstPersonControllerComponent::clone() const
{
    auto copy = std::make_shared<FirstPersonControllerComponent>(*this);
    copy->_owner = nullptr;
    return copy;
}

void FirstPersonControllerComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    json::ObjectReader reader(data);
    if (!reader.isValid())
    {
        throw std::invalid_argument("Invalid FirstPersonController object");
    }
    Settings value;
    value.speed = read(reader, "speed", reader.getNumber("speed"), value.speed);
    value.sensitivity = read(reader, "sensitivity", reader.getNumber("sensitivity"), value.sensitivity);
    value.pitchLimit = read(reader, "pitchLimit", reader.getNumber("pitchLimit"), value.pitchLimit);
    value.jumpKey = choice<JumpKey>(reader, "jumpKey", jumpKeys);
    setSettings(value);
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> FirstPersonControllerComponent::serialize(const std::filesystem::path& base)
{
    auto data = Component::serialize(base);
    auto& obj = data->objectValue();
    obj["speed"] = json::JSON(_settings.speed);
    obj["sensitivity"] = json::JSON(_settings.sensitivity);
    obj["pitchLimit"] = json::JSON(_settings.pitchLimit);
    obj["jumpKey"] = json::JSON(jumpKeys[static_cast<size_t>(_settings.jumpKey)]);
    return data;
}

std::shared_ptr<json::JsonNode> FirstPersonControllerComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

BG2E_SCENE_REGISTER_COMPONENT(FirstPersonControllerComponent);

void ColliderComponent::setSettings(const Settings& value)
{
    if (_bakedSurface && value.kind != _settings.kind)
    {
        throw std::invalid_argument("Change the generated collision representation in Volume");
    }
    validateMaterial(value.friction, value.restitution);
    validateVolume(value);
    _settings = value;
}

void RigidBodyComponent::setSettings(const Settings& value)
{
    if (static_cast<size_t>(value.motionQuality) >= motionQualities.size())
    {
        std::cerr << "Invalid rigid body motion quality\n";
        return;
    }
    validateMaterial(value.friction, value.restitution);
    if (static_cast<size_t>(value.mode) >= modes.size() || !positive(value.mass) || !positive(value.density) ||
        !unitInterval(value.linearDamping) || !unitInterval(value.angularDamping) ||
        !finiteVector(value.linearVelocity) || !finiteVector(value.angularVelocity))
    {
        throw std::invalid_argument("Invalid rigid body motion, mass, density, damping or velocity");
    }
    _settings = value;
}

physics::BodySettings RigidBodyComponent::bodySettings() const
{
    physics::BodySettings result;
    result.motion = _settings.mode == Mode::Dynamic ? physics::Motion::Dynamic : physics::Motion::Kinematic;
    result.motionQuality = _settings.motionQuality;
    if (_settings.useDensity)
    {
        result.mass = physics::Density{_settings.density};
    }
    else
    {
        result.mass = physics::Mass{_settings.mass};
    }
    result.friction = _settings.friction;
    result.restitution = _settings.restitution;
    result.linearDamping = _settings.linearDamping;
    result.angularDamping = _settings.angularDamping;
    result.allowSleep = _settings.allowSleep;
    result.linearVelocity = _settings.linearVelocity;
    result.angularVelocity = _settings.angularVelocity;
    return result;
}

std::shared_ptr<Component> ColliderComponent::clone() const
{
    auto copy = std::make_shared<ColliderComponent>(*this);
    copy->_owner = nullptr;
    return copy;
}

void ColliderComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    json::ObjectReader reader(data);
    if (!reader.isValid())
    {
        throw std::invalid_argument("Invalid ColliderComponent representation");
    }
    Settings value;
    value.kind = choice<Kind>(reader, "kind", kinds);
    value.size = read(reader, "size", reader.getGlmVec3("size"), value.size);
    value.radius = read(reader, "radius", reader.getNumber("radius"), value.radius);
    value.height = read(reader, "height", reader.getNumber("height"), value.height);
    value.offset = read(reader, "offset", reader.getGlmVec3("offset"), value.offset);
    value.rotation = read(reader, "rotation", reader.getGlmVec3("rotation"), value.rotation);
    value.friction = read(reader, "friction", reader.getNumber("friction"), value.friction);
    value.restitution = read(reader, "restitution", reader.getNumber("restitution"), value.restitution);
    std::shared_ptr<const physics::TriangleMesh> baked;
    if (data->objectValue().contains("bakedSurface"))
    {
        if (value.kind != Kind::TriangleMesh && value.kind != Kind::ConvexHull)
        {
            throw std::invalid_argument("Baked collision requires a mesh or convex hull");
        }
        baked = readSurface(reader);
    }
    setSettings(value);
    _bakedSurface = std::move(baked);
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> ColliderComponent::serialize(const std::filesystem::path& base)
{
    auto data = Component::serialize(base);
    auto& obj = data->objectValue();
    obj["kind"] = json::JSON(kinds[static_cast<size_t>(_settings.kind)]);
    if (_bakedSurface)
    {
        std::string points, indices;
        points.reserve(_bakedSurface->vertices.size() * 24);
        indices.reserve(_bakedSurface->triangles.size() * 24);
        for (auto point : _bakedSurface->vertices)
        {
            for (int axis = 0; axis < 3; ++axis)
            {
                appendWord(points, std::bit_cast<uint32_t>(point[axis]));
            }
        }
        for (auto triangle : _bakedSurface->triangles)
        {
            for (int corner = 0; corner < 3; ++corner)
            {
                appendWord(indices, triangle[corner]);
            }
        }
        obj["bakedSurface"] = json::JSON(json::JsonObject{{"version", json::JSON(1)},
            {"positions", json::JSON(std::move(points))}, {"triangles", json::JSON(std::move(indices))}});
    }
    obj["size"] = json::JSON(_settings.size);
    obj["radius"] = json::JSON(_settings.radius);
    obj["height"] = json::JSON(_settings.height);
    obj["offset"] = json::JSON(_settings.offset);
    obj["rotation"] = json::JSON(_settings.rotation);
    obj["friction"] = json::JSON(_settings.friction);
    obj["restitution"] = json::JSON(_settings.restitution);
    return data;
}

std::shared_ptr<json::JsonNode> ColliderComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

BG2E_SCENE_REGISTER_COMPONENT(ColliderComponent);

void TriggerComponent::setSettings(const Settings& value)
{
    if (static_cast<size_t>(value.kind) > static_cast<size_t>(Kind::Cylinder))
    {
        throw std::invalid_argument("A trigger requires a primitive volume");
    }
    validateVolume(value.volume());
    _settings = value;
}

std::shared_ptr<Component> TriggerComponent::clone() const
{
    auto copy = std::make_shared<TriggerComponent>(*this);
    copy->_owner = nullptr;
    return copy;
}

void TriggerComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    json::ObjectReader reader(data);
    if (!reader.isValid())
    {
        throw std::invalid_argument("Invalid TriggerComponent representation");
    }
    Settings value;
    value.kind = choice<Kind>(reader, "kind", kinds);
    value.size = read(reader, "size", reader.getGlmVec3("size"), value.size);
    value.radius = read(reader, "radius", reader.getNumber("radius"), value.radius);
    value.height = read(reader, "height", reader.getNumber("height"), value.height);
    value.offset = read(reader, "offset", reader.getGlmVec3("offset"), value.offset);
    value.rotation = read(reader, "rotation", reader.getGlmVec3("rotation"), value.rotation);
    value.triggerMask = readMask(reader);
    setSettings(value);
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> TriggerComponent::serialize(const std::filesystem::path& base)
{
    auto data = Component::serialize(base);
    auto& obj = data->objectValue();
    obj["kind"] = json::JSON(kinds[static_cast<size_t>(_settings.kind)]);
    obj["size"] = json::JSON(_settings.size);
    obj["radius"] = json::JSON(_settings.radius);
    obj["height"] = json::JSON(_settings.height);
    obj["offset"] = json::JSON(_settings.offset);
    obj["rotation"] = json::JSON(_settings.rotation);
    obj["triggerMask"] = json::JSON(maskWord(_settings.triggerMask));
    return data;
}

std::shared_ptr<json::JsonNode> TriggerComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

BG2E_SCENE_REGISTER_COMPONENT(TriggerComponent);

std::shared_ptr<Component> RigidBodyComponent::clone() const
{
    auto copy = std::make_shared<RigidBodyComponent>(*this);
    copy->_owner = nullptr;
    return copy;
}

void RigidBodyComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    json::ObjectReader reader(data);
    if (!reader.isValid())
    {
        throw std::invalid_argument("Invalid RigidBodyComponent representation");
    }
    Settings value;
    value.mode = choice<Mode>(reader, "mode", modes);
    if (reader.node()->objectValue().contains("motionQuality"))
    {
        const auto quality = reader.getString("motionQuality");
        const auto it = quality ? std::find(motionQualities.begin(), motionQualities.end(), *quality)
                                : motionQualities.end();
        if (it != motionQualities.end())
        {
            value.motionQuality = static_cast<physics::MotionQuality>(it - motionQualities.begin());
        }
        else
        {
            std::cerr << "Invalid saved rigid body motion quality; retaining previous quality\n";
            value.motionQuality = _settings.motionQuality;
        }
    }
    value.useDensity = read(reader, "useDensity", reader.getBool("useDensity"), value.useDensity);
    value.mass = read(reader, "mass", reader.getNumber("mass"), value.mass);
    value.density = read(reader, "density", reader.getNumber("density"), value.density);
    value.friction = read(reader, "friction", reader.getNumber("friction"), value.friction);
    value.restitution = read(reader, "restitution", reader.getNumber("restitution"), value.restitution);
    value.linearDamping = read(reader, "linearDamping", reader.getNumber("linearDamping"), value.linearDamping);
    value.angularDamping = read(reader, "angularDamping", reader.getNumber("angularDamping"), value.angularDamping);
    value.allowSleep = read(reader, "allowSleep", reader.getBool("allowSleep"), value.allowSleep);
    value.linearVelocity = read(reader, "linearVelocity", reader.getGlmVec3("linearVelocity"), value.linearVelocity);
    value.triggerMask = readMask(reader);
    value.angularVelocity = read(reader, "angularVelocity", reader.getGlmVec3("angularVelocity"), value.angularVelocity);
    setSettings(value);
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> RigidBodyComponent::serialize(const std::filesystem::path& base)
{
    auto data = Component::serialize(base);
    auto& obj = data->objectValue();
    obj["mode"] = json::JSON(modes[static_cast<size_t>(_settings.mode)]);
    obj["motionQuality"] = json::JSON(motionQualities[static_cast<size_t>(_settings.motionQuality)]);
    obj["useDensity"] = json::JSON(_settings.useDensity);
    obj["mass"] = json::JSON(_settings.mass);
    obj["density"] = json::JSON(_settings.density);
    obj["friction"] = json::JSON(_settings.friction);
    obj["restitution"] = json::JSON(_settings.restitution);
    obj["linearDamping"] = json::JSON(_settings.linearDamping);
    obj["angularDamping"] = json::JSON(_settings.angularDamping);
    obj["allowSleep"] = json::JSON(_settings.allowSleep);
    obj["linearVelocity"] = json::JSON(_settings.linearVelocity);
    obj["triggerMask"] = json::JSON(maskWord(_settings.triggerMask));
    obj["angularVelocity"] = json::JSON(_settings.angularVelocity);
    return data;
}

std::shared_ptr<json::JsonNode> RigidBodyComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

BG2E_SCENE_REGISTER_COMPONENT(RigidBodyComponent);

}
