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
#include <bg2e/math/glm.hpp>

#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

namespace bg2e::physics {

// Right-handed domain coordinates in metres. Scene transforms remain float.
struct Pose {
    glm::dvec3 position{0.0};
    glm::quat orientation{1, 0, 0, 0};
};

struct Box {
    glm::vec3 size;
};

struct Sphere {
    float radius;
};

// Both axial primitives are Y-aligned. Height includes both capsule caps.
struct Capsule {
    float radius;
    float height;
};

struct Cylinder {
    float radius;
    float height;
};

struct ConvexHull {
    std::vector<glm::vec3> points;
};

struct TriangleMesh {
    std::vector<glm::vec3> vertices;
    std::vector<glm::uvec3> triangles; // Counterclockwise, single-sided, static only.
};

class Shape;
using ShapePtr = std::shared_ptr<const Shape>;

struct ShapePart {
    ShapePtr shape;
    Pose localPose;
};

using Compound = std::vector<ShapePart>;
using Geometry = std::variant<Box, Sphere, Capsule, Cylinder, ConvexHull, TriangleMesh, Compound>;

class BG2E_API Shape final {
public:
    ~Shape();
    Shape(const Shape&) = delete;
    Shape& operator=(const Shape&) = delete;

    const Geometry& geometry() const;
    bool staticOnly() const;

private:
    friend class Runtime;
    friend class World;
    struct Impl;
    explicit Shape(Geometry geometry);

    std::unique_ptr<Impl> _impl;
};

// Initializes shared CPU backend services. Shapes and worlds can outlive the facade.
class BG2E_API Runtime {
public:
    Runtime();

    ShapePtr createShape(Geometry geometry) const;
    bool usesDoublePositions() const;
};

enum class Motion { Static, Kinematic, Dynamic };

struct Mass {
    float kilograms;
};

struct Density {
    float kilogramsPerCubicMetre;
};

struct BodySettings {
    ShapePtr shape;
    Motion motion = Motion::Static;
    Pose pose;
    glm::vec3 linearVelocity{0}; // Centre of mass, m/s in domain axes.
    glm::vec3 angularVelocity{0}; // rad/s in domain axes.
    std::variant<Mass, Density> mass = Density{1000};
    float friction = 0.5f;
    float restitution = 0;
    float linearDamping = 0.05f;
    float angularDamping = 0.05f;
    bool allowSleep = true;
};

struct BodyState {
    Pose pose; // Shape origin, independent of the centre of mass.
    glm::vec3 linearVelocity;
    glm::vec3 angularVelocity;
    bool active;
};

class BodyHandle {
    friend class World;
    std::uint64_t _token = 0;
    std::uint32_t _slot = 0;
};

struct WorldSettings {
    glm::vec3 gravity{0, -9.8f, 0};
    float stepSeconds = 1.0f / 60;
    std::uint32_t maxBodies = 4096;
};

// Serialize access to each world. Invalid input/handles throw invalid_argument,
// capacity exhaustion throws length_error and solver failures throw runtime_error.
class BG2E_API World final {
public:
    explicit World(const Runtime&, WorldSettings settings = {});
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    bool contains(BodyHandle body) const;
    ShapePtr shape(BodyHandle body) const;
    BodyState state(BodyHandle body) const;
    float stepSeconds() const;
    glm::vec3 gravity() const;

    BodyHandle createBody(const BodySettings& settings);
    void destroyBody(BodyHandle body);
    void setGravity(glm::vec3 acceleration);
    void setPose(BodyHandle body, const Pose& pose);
    void applyImpulse(BodyHandle body, glm::vec3 impulse);
    void setAwake(BodyHandle body, bool awake);
    // The target drives one fixed step. Its velocity is readable until the
    // next target or, if not renewed, the start of the following step.
    void setKinematicTarget(BodyHandle body, const Pose& nextPose);
    void step();

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

}
