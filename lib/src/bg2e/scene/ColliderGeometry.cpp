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
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include "ColliderTransform.hpp"
#include "RigidBodyFrame.hpp"
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/TriggerComponent.hpp>
#include <bg2e/scene/Node.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace bg2e::scene {
namespace {

using Kind = ColliderComponent::Kind;

glm::mat4 local(Node& node)
{
    return node.transform() ? node.transform()->matrix() : glm::mat4(1);
}

float validateAffine(const glm::mat4& m)
{
    for (int i = 0; i < 4; ++i)
    {
        for (int j = 0; j < 4; ++j)
        {
            if (!std::isfinite(m[i][j]))
            {
                throw std::invalid_argument("Non-finite collision transform");
            }
        }
        if (m[i].w != (i == 3 ? 1 : 0))
        {
            throw std::invalid_argument("Collision transforms must be affine");
        }
    }
    const auto determinant = glm::determinant(glm::mat3(m));
    if (!std::isfinite(determinant) || determinant == 0)
    {
        throw std::invalid_argument("Singular collision transform");
    }
    return determinant;
}

RigidBodyComponent::Frame split(const glm::mat4& m)
{
    const auto determinant = validateAffine(m);
    auto scale = TransformComponent::extractScale(m);
    // Keep an odd reflection in signed scale, never in the quaternion.
    if (determinant < 0)
    {
        scale.x = -scale.x;
    }
    glm::mat3 axes(m);
    for (int i = 0; i < 3; ++i)
    {
        if (!std::isfinite(scale[i]) || scale[i] == 0)
        {
            throw std::invalid_argument("Invalid collision scale");
        }
        axes[i] /= scale[i];
    }
    constexpr float tolerance = 1e-5f;
    if (std::abs(glm::dot(axes[0], axes[1])) > tolerance ||
        std::abs(glm::dot(axes[1], axes[2])) > tolerance ||
        std::abs(glm::dot(axes[2], axes[0])) > tolerance)
    {
        throw std::invalid_argument("Rigid bodies and native primitives cannot represent shear");
    }
    return {{glm::dvec3(m[3]), glm::normalize(glm::quat_cast(axes))}, scale};
}

bool equalScale(float a, float b)
{
    return std::abs(a - b) <= 1e-5f * std::max(a, b);
}

physics::Geometry primitive(const ColliderComponent::Settings& settings, glm::vec3 scale)
{
    scale = glm::abs(scale);
    if (settings.kind == Kind::Box)
    {
        return physics::Box{settings.size * scale};
    }
    if (!equalScale(scale.x, scale.z))
    {
        throw std::invalid_argument("Round colliders need equal X and Z scales");
    }
    if (settings.kind == Kind::Cylinder)
    {
        return physics::Cylinder{settings.radius * scale.x, settings.height * scale.y};
    }
    if (!equalScale(scale.x, scale.y))
    {
        throw std::invalid_argument("Spheres and capsules need uniform scale");
    }
    if (settings.kind == Kind::Capsule)
    {
        return physics::Capsule{settings.radius * scale.x, settings.height * scale.x};
    }
    return physics::Sphere{settings.radius * scale.x};
}

DrawableRenderComponent& meshSource(const ColliderComponent& collider)
{
    if (collider.settings().kind == Kind::TriangleMesh && collider.bodyOwner())
    {
        throw std::invalid_argument("Triangle surfaces are static only. Use convex hulls for moving bodies.");
    }
    auto* source = collider.ownerNode() ? collider.ownerNode()->drawableRender() : nullptr;
    if (!source || !source->isSceneGeometry() || !source->geometry() || !source->submeshesCount())
    {
        throw std::invalid_argument("Mesh colliders require CPU drawable geometry on the same node");
    }
    return *source;
}

// Drawable owners and instances expose the same CPU read contract. Bake the
// full linear map (including shear) into private points, never into the asset.
physics::Geometry meshGeometry(const ColliderComponent& collider, glm::mat4 matrix)
{
    const bool hull = collider.settings().kind == Kind::ConvexHull;
    physics::TriangleMesh output;
    matrix[3] = glm::vec4(0, 0, 0, 1);
    if (const auto& baked = collider.bakedSurface())
    {
        output.vertices.reserve(baked->vertices.size());
        for (auto point : baked->vertices)
        {
            output.vertices.emplace_back(matrix * glm::vec4(point, 1));
        }
        if (hull)
        {
            return physics::ConvexHull{std::move(output.vertices)};
        }
        if (collider.bodyOwner())
        {
            throw std::invalid_argument("Triangle surfaces are static only. Use a convex hull for moving bodies.");
        }
        output.triangles = baked->triangles;
        if (validateAffine(matrix) < 0)
        {
            for (auto& triangle : output.triangles)
            {
                std::swap(triangle.y, triangle.z);
            }
        }
        return output;
    }
    auto& source = meshSource(collider);
    const auto mesh = source.geometry();
    for (uint32_t sub = 0; sub < source.submeshesCount(); ++sub)
    {
        const auto transform = matrix * source.submeshTransform(sub);
        const bool flip = validateAffine(transform) < 0;
        const auto range = mesh->submeshes.at(sub);
        if (range.indexCount % 3 || range.firstIndex > mesh->indices.size() ||
            range.indexCount > mesh->indices.size() - range.firstIndex)
        {
            throw std::invalid_argument("Invalid collision submesh range");
        }
        // A vertex shared across submeshes can have a different transform.
        std::unordered_map<uint32_t, uint32_t> remap;
        for (size_t i = 0; i < range.indexCount; i += 3)
        {
            glm::uvec3 triangle;
            for (int j = 0; j < 3; ++j)
            {
                const auto index = mesh->indices[range.firstIndex + i + j];
                if (index >= mesh->vertices.size() || output.vertices.size() >= std::numeric_limits<uint32_t>::max())
                {
                    throw std::invalid_argument("Invalid collision vertex index");
                }
                const auto [it, added] = remap.try_emplace(index, static_cast<uint32_t>(output.vertices.size()));
                if (added)
                {
                    output.vertices.emplace_back(transform * glm::vec4(mesh->vertices[index].position, 1));
                }
                triangle[j] = it->second;
            }
            if (!hull)
            {
                if (flip)
                {
                    std::swap(triangle.y, triangle.z);
                }
                output.triangles.push_back(triangle);
            }
        }
    }
    if (hull)
    {
        return physics::ConvexHull{std::move(output.vertices)};
    }
    return output;
}

bool hasPiece(Node& node)
{
    if (node.getComponent<ColliderComponent>())
    {
        return true;
    }
    for (const auto& child : node.children())
    {
        if (child->enabled() && !child->getComponent<PhysicsDomainComponent>() &&
            !child->getComponent<RigidBodyComponent>() && hasPiece(*child))
        {
            return true;
        }
    }
    return false;
}

}

RigidBodyComponent::Frame RigidBodyComponent::frame() const
{
    Frame result;
    if (const auto* error = detail::rigidBodyFrame(ownerNode(), result))
    {
        throw std::invalid_argument(error);
    }
    return result;
}

PhysicsDomainComponent* ColliderComponent::domain() const
{
    return ownerNode() ? ownerNode()->physicsDomain() : nullptr;
}

RigidBodyComponent* ColliderComponent::bodyOwner() const
{
    for (auto* node = ownerNode(); node; node = node->parent())
    {
        if (node->getComponent<PhysicsDomainComponent>())
        {
            break;
        }
        if (auto* body = node->getComponent<RigidBodyComponent>())
        {
            return body;
        }
    }
    return nullptr;
}

bool ColliderComponent::usesMesh() const
{
    return _settings.kind == Kind::ConvexHull || _settings.kind == Kind::TriangleMesh;
}

physics::CharacterSettings CharacterControllerComponent::configuration() const
{
    auto* root = ownerNode();
    if (!root || !root->parent() || !root->parent()->getComponent<PhysicsDomainComponent>() ||
        root->getComponent<PhysicsDomainComponent>())
    {
        throw std::invalid_argument("Place the character directly under a physics domain");
    }
    const auto frame = split(local(*root));
    const glm::vec3 up(0, 1, 0);
    if (glm::distance(frame.scale, glm::vec3(1)) > 1e-5f ||
        glm::distance(frame.pose.orientation * up, up) > 1e-5f)
    {
        throw std::invalid_argument("Use only translation and yaw on the character root");
    }
    physics::CharacterSettings result;
    result.maxSlopeDegrees = _settings.maxSlopeDegrees;
    result.stepHeight = _settings.stepHeight;
    result.jumpSpeed = _settings.jumpSpeed;
    bool found = false;
    const auto visit = [&](auto&& recurse, Node& node, glm::mat4 matrix) -> void
    {
        if (node.getComponent<RigidBodyComponent>())
        {
            throw std::invalid_argument("A character cannot also own a rigid body");
        }
        if (auto* collider = node.getComponent<ColliderComponent>())
        {
            const auto& settings = collider->settings();
            if (found || settings.kind != Kind::Capsule)
            {
                throw std::invalid_argument("A character requires exactly one capsule and no other colliders");
            }
            for (auto* parent = &node; parent != root; parent = parent->parent())
            {
                if (parent->camera() && root->getComponent<FirstPersonControllerComponent>())
                {
                    throw std::invalid_argument("Keep the capsule outside the moving camera branch");
                }
            }
            const auto part = split(matrix * detail::colliderTransform(settings));
            result.capsule = std::get<physics::Capsule>(primitive(settings, part.scale));
            if (glm::distance(part.pose.orientation * up, up) > 1e-5f ||
                glm::distance(part.pose.position, glm::dvec3(0, result.capsule.height * 0.5, 0)) > 1e-4)
            {
                throw std::invalid_argument("Center the upright capsule half its height above the character feet");
            }
            found = true;
        }
        for (const auto& child : node.children())
        {
            if (!child->disabled() && !child->getComponent<PhysicsDomainComponent>())
            {
                recurse(recurse, *child, matrix * local(*child));
            }
        }
    };
    visit(visit, *root, glm::mat4(1));
    if (!found)
    {
        throw std::invalid_argument("Missing enabled character capsule");
    }
    return result;
}

Node* FirstPersonControllerComponent::eyes() const
{
    auto* root = ownerNode();
    if (!root || !root->getComponent<CharacterControllerComponent>())
    {
        throw std::invalid_argument("Add First Person Controller to a character root");
    }
    auto* view = camera();
    return view ? view->ownerNode() : nullptr;
}

void CharacterControllerComponent::collectDependencyIssues(const ComponentValidationContext&,
    std::vector<ComponentIssue>& issues) const
{
    try
    {
        configuration();
    }
    catch (const std::invalid_argument& error)
    {
        issues.push_back({"physics.character", ComponentIssueSeverity::Error, error.what(),
            "Use a domain child with a capsule of height 1.8 m, radius 0.3 m and Y offset 0.9 m."});
    }
}

void FirstPersonControllerComponent::collectDependencyIssues(const ComponentValidationContext&,
    std::vector<ComponentIssue>& issues) const
{
    try
    {
        eyes();
    }
    catch (const std::invalid_argument& error)
    {
        issues.push_back({"physics.eyes", ComponentIssueSeverity::Error, error.what(),
            "Attach the player controller to a character node."});
    }
}

physics::Geometry TriggerComponent::geometry(physics::Pose& domainPose) const
{
    const auto volume = _settings.volume();
    auto matrix = detail::colliderTransform(volume);
    for (auto* node = ownerNode(); node; node = node->parent())
    {
        if (node->getComponent<PhysicsDomainComponent>())
        {
            const auto frame = split(matrix);
            domainPose = frame.pose;
            return primitive(volume, frame.scale);
        }
        matrix = local(*node) * matrix;
    }
    throw std::invalid_argument("Trigger is outside a physics domain");
}

const char* TriggerBaseComponent::sensorGeometry(physics::Pose& pose, physics::Geometry& geometry) const
{
    const auto shape = volume();
    auto matrix = detail::colliderTransform(shape);
    auto* node = ownerNode();
    while (node && !node->getComponent<PhysicsDomainComponent>())
    {
        matrix = local(*node) * matrix;
        node = node->parent();
    }
    if (!node)
    {
        return "Trigger is outside a physics domain";
    }

    RigidBodyComponent::Frame frame;
    if (const auto* error = detail::collisionFrame(matrix, frame))
    {
        return error;
    }
    // A plugin can supply a primitive directly, bypassing TriggerComponent::setSettings.
    const auto scale = glm::abs(frame.scale);
    const auto positive = [](float value)
    {
        return std::isfinite(value) && value > 0;
    };
    if (shape.kind == Kind::Box)
    {
        const auto half = shape.size * scale * 0.5f;
        if (!positive(half.x) || !positive(half.y) || !positive(half.z))
        {
            return "Trigger box dimensions must be finite and positive";
        }
    }
    else
    {
        if (shape.kind != Kind::Sphere && shape.kind != Kind::Cylinder && shape.kind != Kind::Capsule)
        {
            return "A trigger requires a primitive volume";
        }
        const float radius = shape.radius * scale.x;
        const float height = shape.height * (shape.kind == Kind::Cylinder ? scale.y : scale.x);
        if (!positive(radius) || (shape.kind == Kind::Cylinder && !positive(height * 0.5f)) ||
            (shape.kind == Kind::Capsule && (!positive(height) || height < 2 * radius)))
        {
            return "Invalid trigger radius or height";
        }
        if (!equalScale(scale.x, scale.z))
        {
            return "Round colliders need equal X and Z scales";
        }
        if (shape.kind != Kind::Cylinder && !equalScale(scale.x, scale.y))
        {
            return "Spheres and capsules need uniform scale";
        }
    }
    pose = frame.pose;
    geometry = primitive(shape, scale);
    return nullptr;
}

void TriggerBaseComponent::collectDependencyIssues(const ComponentValidationContext&,
    std::vector<ComponentIssue>& issues) const
{
    physics::Pose pose;
    physics::Geometry geometry;
    if (const auto* error = sensorGeometry(pose, geometry))
    {
        issues.push_back({"physics.trigger", ComponentIssueSeverity::Error, error,
            "Use a trigger within a physics domain with compatible dimensions and scale."});
    }
}

glm::mat4 ColliderComponent::relativeMatrix() const
{
    auto matrix = detail::colliderTransform(_settings);
    for (auto* node = ownerNode(); node; node = node->parent())
    {
        if (node->getComponent<PhysicsDomainComponent>())
        {
            validateAffine(matrix);
            return matrix;
        }
        if (auto* body = node->getComponent<RigidBodyComponent>())
        {
            // The solver applies the owner's translation and rotation.
            return glm::scale(glm::mat4(1), body->frame().scale) * matrix;
        }
        matrix = local(*node) * matrix;
    }
    throw std::invalid_argument("Collider is outside a physics domain");
}

physics::ShapePart ColliderComponent::buildPart(const physics::Runtime& runtime) const
{
    auto matrix = relativeMatrix();
    if (usesMesh())
    {
        validateAffine(matrix);
        return {runtime.createShape(meshGeometry(*this, matrix)), {glm::dvec3(matrix[3])}};
    }
    const auto frame = split(matrix);
    return {runtime.createShape(primitive(_settings, frame.scale)), frame.pose};
}

void ColliderComponent::collectDependencyIssues(const ComponentValidationContext&,
    std::vector<ComponentIssue>& issues) const
{
    if (auto* body = bodyOwner())
    {
        RigidBodyComponent::Frame frame;
        if (const auto* error = detail::rigidBodyFrame(body->ownerNode(), frame))
        {
            issues.push_back({"physics.collider", ComponentIssueSeverity::Error, error,
                "Correct the owning rigid body's transform and placement."});
            return;
        }
    }
    try
    {
        auto matrix = relativeMatrix();
        if (usesMesh())
        {
            validateAffine(matrix);
            if (!_bakedSurface)
            {
                meshSource(*this);
            }
            else if (_settings.kind == Kind::TriangleMesh && bodyOwner())
            {
                throw std::invalid_argument("Use a convex hull for moving bodies");
            }
        }
        else
        {
            primitive(_settings, split(matrix).scale);
        }
    }
    catch (const std::invalid_argument& error)
    {
        issues.push_back({"physics.collider", ComponentIssueSeverity::Error, error.what(),
            "Use a domain-local collider with compatible dimensions, scale and geometry."});
    }
}

void RigidBodyComponent::collectDependencyIssues(const ComponentValidationContext&,
    std::vector<ComponentIssue>& issues) const
{
    Frame result;
    const auto* error = detail::rigidBodyFrame(ownerNode(), result);
    if (!error && !hasPiece(*ownerNode()))
    {
        error = "The rigid body has no enabled collider";
    }
    if (error)
    {
        issues.push_back({"physics.body", ComponentIssueSeverity::Error, error,
            "Place the body within a domain, avoid ancestor scaling and add colliders here or on descendants."});
    }
}

}
