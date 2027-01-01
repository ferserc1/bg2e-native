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

// The adapter builds with hidden visibility. Export the public contract only.
#if !defined(_WIN32) && (defined(__GNUC__) || defined(__clang__))
#pragma GCC visibility push(default)
#endif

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
enum class MotionQuality { Discrete, LinearCast };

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
    MotionQuality motionQuality = MotionQuality::Discrete;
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

struct CharacterSettings {
    Capsule capsule{0.3f, 1.8f};
    float maxSlopeDegrees = 45;
    float stepHeight = 0.3f;
    float jumpSpeed = 5;
};

struct CharacterIntent {
    glm::vec2 velocity{0}; // Domain X and Z in m/s.
    bool jump = false; // One edge, consumed by the next step.
};

struct CharacterState {
    glm::dvec3 feet{0};
    glm::vec3 velocity{0};
    glm::vec3 supportVelocity{0};
    bool grounded = false; // Walkable contact only.
};

class CharacterHandle {
    friend class World;
    std::uint64_t _token = 0;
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

    // World-owned virtual characters stay upright along domain +Y.
    CharacterHandle createCharacter(const CharacterSettings& settings, glm::dvec3 feet,
        glm::vec3 velocity = glm::vec3(0));
    void destroyCharacter(CharacterHandle character);
    CharacterState characterState(CharacterHandle character) const;
    // Planar velocity persists. Jump requests latch until the next solve or teleport.
    void setCharacterIntent(CharacterHandle character, CharacterIntent intent);
    void teleportCharacter(CharacterHandle character, glm::dvec3 feet);

    void step();

private:
    friend class SimulationDelegate;

    struct SolidContact {
        size_t first;
        size_t second;
        glm::vec3 point;
        glm::vec3 normal;
        float relativeSpeed;
    };

    struct SensorContact {
        size_t sensor;
        size_t participant;
        bool character;
    };

    BodyHandle registerBody(const BodySettings& settings, bool sensor);
    bool isActive(BodyHandle body) const;
    void bindParticipant(BodyHandle body, size_t index);
    void bindParticipant(CharacterHandle character, size_t index);
    const std::vector<SensorContact>& sensorContacts() const;
    const std::vector<SolidContact>& solidContacts() const;

    struct Impl;
    std::unique_ptr<Impl> _impl;
};

}

#if !defined(_WIN32) && (defined(__GNUC__) || defined(__clang__))
#pragma GCC visibility pop
#endif
