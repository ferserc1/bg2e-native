# Runtime and World

[Public header](../../../lib/include/bg2e/physics/all.hpp) · [Physics index](index.md) · [Implementation](../../../lib/src/bg2e/physics/World.cpp)

`Runtime()` initializes shared CPU services. `ShapePtr createShape(Geometry geometry) const` validates and owns a copy or moved value. Shapes and worlds can outlive the facade. `bool usesDoublePositions() const` reports the linked backend's position precision.

## Coordinates and timing

Use right-handed domain coordinates in metres, seconds and kilograms. `Pose::position` is a `glm::dvec3`, initially zero. `orientation` is a `glm::quat`, initially identity. Supply a finite nonzero quaternion. The adapter normalizes it. Geometry, velocities, gravity and scene transforms use floats. Backend positions default to float. See [precision and distribution](../../architecture/build_and_distribution.md#cpu-physics-distribution).

`explicit World(const Runtime&, WorldSettings settings = {})` creates a noncopyable solver with independent bodies, characters and contacts.

| WorldSettings field | Default | Constraint |
| --- | --- | --- |
| `gravity` | `{0, -9.8f, 0}` | Finite acceleration in m/s² |
| `stepSeconds` | `1.0f / 60` | Finite and positive |
| `maxBodies` | `4096` | Positive, within the backend body limit |

`float stepSeconds() const` returns the fixed interval. `glm::vec3 gravity() const` reads the local acceleration. `void setGravity(glm::vec3 acceleration)` replaces it. `void step()` advances exactly one interval, including [characters](Characters.md) and [bodies](Bodies.md). The application owns elapsed time, suspension and catch-up policy.

Each world has its own fixed interval. Scene worlds derive it from their [Physics Domain](../scene/PhysicsDomainComponent.md) update frequency when they are created.

Serialize all calls on a world, including reads during a solve. Independent worlds can step concurrently. A world releases its registrations when destroyed. Invalid arguments and stale or foreign handles raise `std::invalid_argument`. Exhausted body slots raise `std::length_error`. Solver capacity failures raise `std::runtime_error`. A failed step carries no rollback guarantee.
