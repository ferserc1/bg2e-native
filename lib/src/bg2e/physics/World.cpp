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

#include <bg2e/physics/all.hpp>

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <map>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <limits>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace bg2e::physics {
namespace {

void trace(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
    std::fputc('\n', stderr);
}

void* checked(void* allocation)
{
    if (!allocation)
    {
        throw std::bad_alloc();
    }
    return allocation;
}

// Jolt's factory, allocator callbacks and type table are process-wide.
struct Backend {
    Backend()
    {
        JPH::RegisterDefaultAllocator();
        static const auto allocate = JPH::Allocate;
        static const auto reallocate = JPH::Reallocate;
        static const auto aligned = JPH::AlignedAllocate;
        JPH::Allocate = [](size_t bytes)
        {
            return checked(allocate(bytes));
        };
        JPH::Reallocate = [](void* ptr, size_t oldSize, size_t bytes)
        {
            return checked(reallocate(ptr, oldSize, bytes));
        };
        JPH::AlignedAllocate = [](size_t bytes, size_t alignment)
        {
            return checked(aligned(bytes, alignment));
        };
        JPH::Trace = trace;
#ifdef JPH_ENABLE_ASSERTS
        JPH::AssertFailed = [](const char* expr, const char* message, const char* file, unsigned line)
        {
            trace("%s:%u: %s (%s)", file, line, expr, message ? message : "");
            return true;
        };
#endif
        JPH::Factory::sInstance = new JPH::Factory();
        try
        {
            JPH::RegisterTypes();
        }
        catch (...)
        {
            release();
            throw;
        }
    }

    ~Backend()
    {
        release();
    }

    void release()
    {
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }
};

void require(bool valid, const char* message)
{
    if (!valid)
    {
        throw std::invalid_argument(message);
    }
}

bool positive(float value)
{
    return std::isfinite(value) && value > 0;
}

void requireFinite(glm::vec3 v)
{
    require(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z), "Non-finite physics vector");
}

JPH::Vec3 vectorOf(glm::vec3 v)
{
    requireFinite(v);
    return {v.x, v.y, v.z};
}

glm::vec3 fromVector(JPH::Vec3 v)
{
    return {v.GetX(), v.GetY(), v.GetZ()};
}

JPH::RVec3 positionOf(glm::dvec3 p)
{
    constexpr auto limit = std::numeric_limits<JPH::Real>::max();
    require(std::abs(p.x) <= limit && std::abs(p.y) <= limit && std::abs(p.z) <= limit,
        "Invalid physics position");
    return {JPH::Real(p.x), JPH::Real(p.y), JPH::Real(p.z)};
}

JPH::Quat rotationOf(glm::quat q)
{
    require(positive(glm::dot(q, q)), "Invalid physics orientation");
    q = glm::normalize(q);
    return {q.x, q.y, q.z, q.w};
}

using Result = JPH::ShapeSettings::ShapeResult;

Result build(const Box& box)
{
    auto half = box.size * 0.5f;
    require(positive(half.x) && positive(half.y) && positive(half.z), "Invalid box size");
    return JPH::BoxShapeSettings(vectorOf(half), std::min({0.05f, half.x, half.y, half.z})).Create();
}

Result build(const Sphere& sphere)
{
    require(positive(sphere.radius), "Invalid sphere radius");
    return JPH::SphereShapeSettings(sphere.radius).Create();
}

Result build(const Capsule& capsule)
{
    require(positive(capsule.radius) && positive(capsule.height) && capsule.height >= 2 * capsule.radius,
        "Capsule height must include both caps");
    return JPH::CapsuleShapeSettings(capsule.height * 0.5f - capsule.radius, capsule.radius).Create();
}

Result build(const Cylinder& cylinder)
{
    auto half = cylinder.height * 0.5f;
    require(positive(cylinder.radius) && positive(half), "Invalid cylinder dimensions");
    return JPH::CylinderShapeSettings(half, cylinder.radius, std::min({0.05f, half, cylinder.radius})).Create();
}

Result build(const ConvexHull& hull)
{
    require(hull.points.size() >= 4, "A convex solid needs at least four points");
    JPH::ConvexHullShapeSettings settings;
    for (auto point : hull.points)
    {
        settings.mPoints.push_back(vectorOf(point));
    }
    return settings.Create();
}

Result build(const TriangleMesh& mesh)
{
    require(!mesh.triangles.empty(), "Empty triangle mesh");
    JPH::MeshShapeSettings settings;
    for (auto point : mesh.vertices)
    {
        requireFinite(point);
        settings.mTriangleVertices.emplace_back(point.x, point.y, point.z);
    }
    const auto& v = mesh.vertices;
    for (auto t : mesh.triangles)
    {
        require(t.x < v.size() && t.y < v.size() && t.z < v.size(), "Invalid triangle index");
        auto normal = glm::cross(v[t.y] - v[t.x], v[t.z] - v[t.x]);
        require(positive(glm::dot(normal, normal)), "Degenerate triangle");
        settings.mIndexedTriangles.emplace_back(t.x, t.y, t.z, 0);
    }
    settings.Sanitize();
    require(settings.mIndexedTriangles.size() == mesh.triangles.size(), "Duplicate or degenerate triangle");
    return settings.Create();
}

}

Runtime::Runtime()
{
    static Backend backend;
}

bool Runtime::usesDoublePositions() const
{
    return sizeof(JPH::Real) == sizeof(double);
}

struct Shape::Impl {
    Geometry geometry;
    JPH::ShapeRefC native;
};

Shape::Shape(Geometry geometry)
    : _impl(std::make_unique<Impl>())
{
    auto result = std::visit([](const auto& data) -> Result
    {
        if constexpr (std::is_same_v<std::decay_t<decltype(data)>, Compound>)
        {
            require(!data.empty(), "Empty compound shape");
            JPH::StaticCompoundShapeSettings settings;
            for (const auto& part : data)
            {
                require(part.shape != nullptr, "Missing compound child");
                settings.AddShape(vectorOf(glm::vec3(part.localPose.position)),
                    rotationOf(part.localPose.orientation), part.shape->_impl->native.GetPtr());
            }
            return settings.Create();
        }
        else
        {
            return build(data);
        }
    }, geometry);
    if (result.HasError())
    {
        throw std::invalid_argument(result.GetError().c_str());
    }
    _impl->native = result.Get();
    require(staticOnly() || positive(_impl->native->GetVolume()), "Invalid solid volume");
    _impl->geometry = std::move(geometry);
}

Shape::~Shape() = default;

const Geometry& Shape::geometry() const
{
    return _impl->geometry;
}

bool Shape::staticOnly() const
{
    return _impl->native->MustBeStatic();
}

ShapePtr Runtime::createShape(Geometry geometry) const
{
    return ShapePtr(new Shape(std::move(geometry)));
}

struct World::Impl : JPH::ContactListener {
    struct Slot {
        JPH::BodyID id;
        std::uint64_t token = 0;
        ShapePtr shape;
        bool targeted = false;
        bool consumed = false;
        bool isSensor = false;
        size_t participant = SIZE_MAX;
    };

    static constexpr JPH::ObjectLayer fixed = 0;
    static constexpr JPH::ObjectLayer moving = 1;
    static constexpr JPH::ObjectLayer sensor = 2;
    static constexpr JPH::BroadPhaseLayer sensorLayer{2};

    // Keep sensors out of the virtual character's bounded support contact list.
    struct SolidFilter final : JPH::ObjectLayerFilter {
        bool ShouldCollide(JPH::ObjectLayer layer) const override
        {
            return layer != sensor;
        }
    };

    // Each world runs a single-threaded Jolt job system. Only the worker
    // solving this world writes its contact list until the batch barrier.
    std::vector<SensorContact> contacts;
    std::vector<SolidContact> solids;
    size_t sensorCount = 0;

    void recordContact(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold)
    {
        if (manifold.mPenetrationDepth < 0)
        {
            return;
        }
        if (a.IsSensor() || b.IsSensor())
        {
            const auto& volume = a.IsSensor() ? a : b;
            const auto& body = a.IsSensor() ? b : a;
            const auto participant = slots[body.GetID().GetIndex()].participant;
            if (!body.IsStatic() && participant != SIZE_MAX)
            {
                contacts.push_back({slots[volume.GetID().GetIndex()].participant, participant, false});
            }
            return;
        }

        const auto first = slots[a.GetID().GetIndex()].participant;
        const auto second = slots[b.GetID().GetIndex()].participant;
        if (first == SIZE_MAX || second == SIZE_MAX || manifold.mRelativeContactPointsOn1.empty())
        {
            return;
        }
        const auto point = manifold.mBaseOffset +
            (manifold.mRelativeContactPointsOn1[0] + manifold.mRelativeContactPointsOn2[0]) * 0.5f;
        const auto speed = (a.GetPointVelocity(point) - b.GetPointVelocity(point)).Length();
        solids.push_back({first, second, fromVector(JPH::Vec3(point)), -fromVector(manifold.mWorldSpaceNormal), speed});
    }

    void OnContactAdded(const JPH::Body& a, const JPH::Body& b,
        const JPH::ContactManifold& manifold, JPH::ContactSettings&) override
    {
        recordContact(a, b, manifold);
    }

    void OnContactPersisted(const JPH::Body& a, const JPH::Body& b,
        const JPH::ContactManifold& manifold, JPH::ContactSettings&) override
    {
        recordContact(a, b, manifold);
    }

    float duration;
    std::vector<Slot> slots;
    std::vector<BodyHandle> targets;
    JPH::BroadPhaseLayerInterfaceTable layers{3, 3};
    JPH::ObjectLayerPairFilterTable pairs{3};
    std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> filter;
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    JPH::TempAllocatorMalloc scratch;
    JPH::PhysicsSystem system;

    struct Character {
        JPH::Ref<JPH::CharacterVirtual> controller;
        CharacterSettings settings;
        size_t participant = SIZE_MAX;
        CharacterIntent intent;
        glm::vec3 momentum{0}; // Excludes the replaceable planar command.

        bool grounded() const
        {
            return controller->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
        }
    };
    std::map<std::uint64_t, Character> characters;

    Character& character(std::uint64_t token)
    {
        auto it = characters.find(token);
        require(it != characters.end(), "Invalid character handle");
        return it->second;
    }

    void refresh(Character& entry)
    {
        entry.controller->RefreshContacts(system.GetDefaultBroadPhaseLayerFilter(moving),
            SolidFilter{}, {}, {}, scratch);
    }

    void walk(Character& entry)
    {
        auto& controller = *entry.controller;
        // Bodies may have been replaced or retargeted since the last contact.
        refresh(entry);
        controller.UpdateGroundVelocity();
        const auto ground = fromVector(controller.GetGroundVelocity());
        const bool jump = std::exchange(entry.intent.jump, false);
        if (entry.grounded() && entry.momentum.y <= ground.y + 0.1f)
        {
            entry.momentum = ground;
            if (jump)
            {
                entry.momentum.y += entry.settings.jumpSpeed;
            }
        }
        // ExtendedUpdate applies weight to other bodies. Integrate our own
        // acceleration here, retaining support motion through flight.
        entry.momentum += fromVector(system.GetGravity()) * duration;
        const auto planar = entry.intent.velocity;
        controller.SetLinearVelocity(vectorOf(entry.momentum + glm::vec3(planar.x, 0, planar.y)));
        JPH::CharacterVirtual::ExtendedUpdateSettings update;
        update.mWalkStairsStepUp = JPH::Vec3::sAxisY() * entry.settings.stepHeight;
        update.mStickToFloorStepDown = -update.mWalkStairsStepUp;
        const auto start = controller.GetPosition();
        controller.ExtendedUpdate(duration, system.GetGravity(), update,
            system.GetDefaultBroadPhaseLayerFilter(moving), SolidFilter{},
            {}, {}, scratch);
        if (entry.momentum.y > 0 && !entry.grounded())
        {
            // A ceiling can stop ascent before the ballistic apex.
            const float rise = float(controller.GetPosition().GetY() - start.GetY());
            entry.momentum.y = std::min(entry.momentum.y, std::max(0.0f, rise / duration));
        }
    }

    explicit Impl(const WorldSettings& settings)
        : duration(settings.stepSeconds), slots(settings.maxBodies)
    {
        targets.reserve(settings.maxBodies);
        layers.MapObjectToBroadPhaseLayer(fixed, JPH::BroadPhaseLayer(0));
        layers.MapObjectToBroadPhaseLayer(moving, JPH::BroadPhaseLayer(1));
        layers.MapObjectToBroadPhaseLayer(sensor, sensorLayer);
        pairs.EnableCollision(sensor, moving);
        pairs.EnableCollision(fixed, moving);
        pairs.EnableCollision(moving, moving);
        filter = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(layers, 3, pairs, 3);
        system.Init(settings.maxBodies, 0, 65536, 10240, layers, *filter, pairs);
        system.SetGravity(vectorOf(settings.gravity));
    }

    ~Impl()
    {
        for (const auto& slot : slots)
        {
            if (slot.token)
            {
                remove(slot.id);
            }
        }
    }

    JPH::BodyInterface& bodies()
    {
        return system.GetBodyInterface();
    }

    bool contains(BodyHandle handle) const
    {
        return handle._token && handle._slot < slots.size() && slots[handle._slot].token == handle._token;
    }

    Slot& lookup(BodyHandle handle)
    {
        require(contains(handle), "Invalid, expired or foreign body handle");
        return slots[handle._slot];
    }

    void remove(JPH::BodyID id)
    {
        bodies().RemoveBody(id);
        bodies().DestroyBody(id);
    }
};

World::World(const Runtime&, WorldSettings settings)
{
    require(positive(settings.stepSeconds), "Invalid fixed step");
    require(settings.maxBodies > 0 && settings.maxBodies <= JPH::PhysicsSystem::cMaxBodiesLimit, "Invalid body capacity");
    _impl = std::make_unique<Impl>(settings);
}

World::~World() = default;

bool World::contains(BodyHandle handle) const
{
    return _impl->contains(handle);
}

ShapePtr World::shape(BodyHandle handle) const
{
    return _impl->lookup(handle).shape;
}

BodyState World::state(BodyHandle handle) const
{
    auto id = _impl->lookup(handle).id;
    auto& bodies = _impl->bodies();
    JPH::RVec3 p;
    JPH::Quat q;
    bodies.GetPositionAndRotation(id, p, q);
    JPH::Vec3 linear, angular;
    bodies.GetLinearAndAngularVelocity(id, linear, angular);
    Pose pose{{p.GetX(), p.GetY(), p.GetZ()}, {q.GetW(), q.GetX(), q.GetY(), q.GetZ()}};
    return {pose, fromVector(linear), fromVector(angular), bodies.IsActive(id)};
}

float World::stepSeconds() const
{
    return _impl->duration;
}

glm::vec3 World::gravity() const
{
    return fromVector(_impl->system.GetGravity());
}

void World::setGravity(glm::vec3 acceleration)
{
    _impl->system.SetGravity(vectorOf(acceleration));
}

BodyHandle World::createBody(const BodySettings& settings)
{
    return registerBody(settings, false);
}

bool World::isActive(BodyHandle body) const
{
    return _impl->bodies().IsActive(_impl->lookup(body).id);
}

void World::bindParticipant(BodyHandle body, size_t index)
{
    _impl->lookup(body).participant = index;
    // Standalone worlds without scene participants need no contact callbacks.
    if (!_impl->system.GetContactListener())
    {
        _impl->system.SetContactListener(_impl.get());
    }
}

void World::bindParticipant(CharacterHandle character, size_t index)
{
    _impl->character(character._token).participant = index;
}

const std::vector<World::SensorContact>& World::sensorContacts() const
{
    return _impl->contacts;
}

const std::vector<World::SolidContact>& World::solidContacts() const
{
    return _impl->solids;
}

BodyHandle World::registerBody(const BodySettings& settings, bool sensor)
{
    require(settings.shape != nullptr, "Missing body shape");
    auto shape = settings.shape->_impl->native.GetPtr();
    bool fixed = settings.motion == Motion::Static;
    require(fixed || !shape->MustBeStatic(), "Triangle meshes require static bodies");
    require(std::isfinite(settings.friction) && settings.friction >= 0, "Invalid friction");
    require(settings.restitution >= 0 && settings.restitution <= 1, "Invalid restitution");
    require(settings.linearDamping >= 0 && settings.linearDamping <= 1 &&
        settings.angularDamping >= 0 && settings.angularDamping <= 1, "Invalid damping");

    JPH::EMotionType motion;
    switch (settings.motion)
    {
    case Motion::Static:
        motion = JPH::EMotionType::Static;
        break;
    case Motion::Kinematic:
        motion = JPH::EMotionType::Kinematic;
        break;
    case Motion::Dynamic:
        motion = JPH::EMotionType::Dynamic;
        break;
    default:
        throw std::invalid_argument("Invalid motion type");
    }
    JPH::BodyCreationSettings body(shape, positionOf(settings.pose.position),
        rotationOf(settings.pose.orientation), motion, fixed ? Impl::fixed : Impl::moving);
    if (settings.motionQuality != MotionQuality::Discrete &&
        settings.motionQuality != MotionQuality::LinearCast)
    {
        trace("Invalid body motion quality; using Discrete");
    }
    else if (settings.motionQuality == MotionQuality::LinearCast &&
        motion == JPH::EMotionType::Dynamic && !sensor)
    {
        if (positive(shape->GetInnerRadius()))
        {
            body.mMotionQuality = JPH::EMotionQuality::LinearCast;
        }
        else
        {
            trace("LinearCast requires a positive shape inner radius; using Discrete");
        }
    }
    if (sensor)
    {
        body.mIsSensor = true;
        body.mObjectLayer = Impl::sensor;
        body.mCollideKinematicVsNonDynamic = true;
    }
    body.mFriction = settings.friction;
    body.mRestitution = settings.restitution;
    body.mLinearDamping = settings.linearDamping;
    body.mAngularDamping = settings.angularDamping;
    body.mAllowSleeping = settings.allowSleep;
    body.mLinearVelocity = vectorOf(settings.linearVelocity);
    body.mAngularVelocity = vectorOf(settings.angularVelocity);
    require(body.mLinearVelocity.Length() <= body.mMaxLinearVelocity &&
        body.mAngularVelocity.Length() <= body.mMaxAngularVelocity, "Initial velocity exceeds body limits");
    if (!fixed)
    {
        auto mass = std::get_if<Mass>(&settings.mass);
        float kilograms = mass ? mass->kilograms :
            std::get<Density>(settings.mass).kilogramsPerCubicMetre * shape->GetVolume();
        require(positive(kilograms), "Invalid body mass or density");
        body.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        body.mMassPropertiesOverride.mMass = kilograms;
    }

    auto& bodies = _impl->bodies();
    auto* created = bodies.CreateBody(body);
    if (!created)
    {
        throw std::length_error("World body capacity exhausted");
    }

    auto id = created->GetID();
    try
    {
        bodies.AddBody(id, fixed ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    }
    catch (...)
    {
        if (bodies.IsAdded(id))
        {
            bodies.RemoveBody(id);
        }
        bodies.DestroyBody(id);
        throw;
    }

    // Independent of the native ID sequence, which wraps after 256 reuses.
    static std::atomic<std::uint64_t> nextToken{1};
    BodyHandle handle;
    handle._token = nextToken.fetch_add(1, std::memory_order_relaxed);
    handle._slot = id.GetIndex();
    _impl->slots[handle._slot] = {id, handle._token, settings.shape, false, false, sensor};
    if (sensor)
    {
        ++_impl->sensorCount;
    }
    return handle;
}

void World::destroyBody(BodyHandle handle)
{
    auto& slot = _impl->lookup(handle);
    if (slot.targeted)
    {
        std::erase_if(_impl->targets, [handle](BodyHandle target)
        {
            return target._token == handle._token;
        });
    }
    if (slot.isSensor)
    {
        --_impl->sensorCount;
    }
    _impl->remove(slot.id);
    slot = {};
}

void World::setPose(BodyHandle handle, const Pose& pose)
{
    auto id = _impl->lookup(handle).id;
    _impl->bodies().SetPositionAndRotation(id, positionOf(pose.position),
        rotationOf(pose.orientation), JPH::EActivation::Activate);
}

void World::applyImpulse(BodyHandle handle, glm::vec3 impulse)
{
    auto id = _impl->lookup(handle).id;
    require(_impl->bodies().GetMotionType(id) == JPH::EMotionType::Dynamic, "Impulses require a dynamic body");
    _impl->bodies().AddImpulse(id, vectorOf(impulse));
}

void World::setAwake(BodyHandle handle, bool awake)
{
    auto id = _impl->lookup(handle).id;
    auto& bodies = _impl->bodies();
    require(bodies.GetMotionType(id) == JPH::EMotionType::Dynamic, "Sleep requires a dynamic body");
    if (awake)
    {
        bodies.ActivateBody(id);
    }
    else
    {
        bodies.DeactivateBody(id);
    }
}

void World::setKinematicTarget(BodyHandle handle, const Pose& nextPose)
{
    auto& slot = _impl->lookup(handle);
    auto& bodies = _impl->bodies();
    require(bodies.GetMotionType(slot.id) == JPH::EMotionType::Kinematic, "Expected a kinematic body");
    auto position = positionOf(nextPose.position);
    auto rotation = rotationOf(nextPose.orientation);
    if (!slot.targeted)
    {
        _impl->targets.push_back(handle);
        slot.targeted = true;
    }
    slot.consumed = false;
    bodies.MoveKinematic(slot.id, position, rotation, stepSeconds());
}

CharacterHandle World::createCharacter(const CharacterSettings& settings, glm::dvec3 feet, glm::vec3 velocity)
{
    require(settings.maxSlopeDegrees > 0 && settings.maxSlopeDegrees < 90 &&
        std::isfinite(settings.stepHeight) && settings.stepHeight >= 0 &&
        std::isfinite(settings.jumpSpeed) && settings.jumpSpeed >= 0, "Invalid character settings");
    requireFinite(velocity);
    auto shape = build(settings.capsule);
    if (shape.HasError())
    {
        throw std::invalid_argument(shape.GetError().c_str());
    }
    JPH::CharacterVirtualSettings config;
    config.mShape = shape.Get();
    config.mShapeOffset = JPH::Vec3::sAxisY() * (settings.capsule.height * 0.5f);
    config.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -settings.capsule.radius);
    config.mMaxSlopeAngle = glm::radians(settings.maxSlopeDegrees);
    Impl::Character entry;
    entry.settings = settings;
    entry.momentum = velocity;
    entry.controller = new JPH::CharacterVirtual(&config, positionOf(feet), JPH::Quat::sIdentity(), &_impl->system);
    entry.controller->SetLinearVelocity(vectorOf(velocity));
    _impl->refresh(entry);
    static std::atomic<std::uint64_t> nextToken{1};
    CharacterHandle handle;
    handle._token = nextToken.fetch_add(1, std::memory_order_relaxed);
    _impl->characters.emplace(handle._token, std::move(entry));
    return handle;
}

void World::destroyCharacter(CharacterHandle handle)
{
    require(_impl->characters.erase(handle._token) == 1, "Invalid character handle");
}

CharacterState World::characterState(CharacterHandle handle) const
{
    const auto& entry = _impl->character(handle._token);
    const auto& controller = *entry.controller;
    const auto feet = controller.GetPosition();
    const auto support = entry.grounded() ? fromVector(controller.GetGroundVelocity()) : glm::vec3(0);
    auto velocity = fromVector(controller.GetLinearVelocity());
    velocity.y = entry.momentum.y;
    return {{feet.GetX(), feet.GetY(), feet.GetZ()}, velocity, support, entry.grounded()};
}

void World::setCharacterIntent(CharacterHandle handle, CharacterIntent intent)
{
    require(std::isfinite(intent.velocity.x) && std::isfinite(intent.velocity.y), "Invalid character intent");
    auto& pending = _impl->character(handle._token).intent;
    pending.velocity = intent.velocity;
    pending.jump |= intent.jump;
}

void World::teleportCharacter(CharacterHandle handle, glm::dvec3 feet)
{
    auto& entry = _impl->character(handle._token);
    entry.controller->SetPosition(positionOf(feet));
    entry.controller->SetLinearVelocity(JPH::Vec3::sZero());
    entry.intent = {};
    entry.momentum = glm::vec3(0);
    _impl->refresh(entry);
}

void World::step()
{
    // Keep the solved velocity available for support queries and transfers
    // between ticks. A target that was not renewed stops before the next solve.
    std::erase_if(_impl->targets, [&](BodyHandle handle)
    {
        auto& slot = _impl->lookup(handle);
        if (!slot.consumed)
        {
            slot.consumed = true;
            return false;
        }
        _impl->bodies().SetLinearAndAngularVelocity(slot.id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        slot.targeted = false;
        return true;
    });
    for (auto& [token, entry] : _impl->characters)
    {
        _impl->walk(entry);
    }
    _impl->contacts.clear();
    _impl->solids.clear();
    auto error = _impl->system.Update(stepSeconds(), 1, &_impl->scratch, &_impl->jobs);
    if (error != JPH::EPhysicsUpdateError::None)
    {
        std::string message = "Physics step exceeded capacity:";
        using Error = JPH::EPhysicsUpdateError;
        if ((error & Error::ManifoldCacheFull) != Error::None)
        {
            message += " manifold cache";
        }
        if ((error & Error::BodyPairCacheFull) != Error::None)
        {
            message += " body pairs";
        }
        if ((error & Error::ContactConstraintsFull) != Error::None)
        {
            message += " contact constraints";
        }
        throw std::runtime_error(message);
    }
    // Query support at the solved platform position, including immediately
    // after a landing or a step off the edge.
    for (auto& [token, entry] : _impl->characters)
    {
        _impl->refresh(entry);
        if (_impl->sensorCount && entry.participant != SIZE_MAX)
        {
            JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
            const auto& controller = *entry.controller;
            _impl->system.GetNarrowPhaseQuery().CollideShape(controller.GetShape(), JPH::Vec3::sOne(),
                controller.GetCenterOfMassTransform(), {}, controller.GetPosition(), hits,
                JPH::SpecifiedBroadPhaseLayerFilter(Impl::sensorLayer));
            for (const auto& hit : hits.mHits)
            {
                _impl->contacts.push_back({_impl->slots[hit.mBodyID2.GetIndex()].participant, entry.participant, true});
            }
        }
        if (entry.grounded())
        {
            entry.momentum = fromVector(entry.controller->GetGroundVelocity());
        }
    }
}

}
