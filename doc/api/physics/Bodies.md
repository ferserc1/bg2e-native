# Bodies, materials and handles

[Public header](../../../lib/include/bg2e/physics/all.hpp) · [World](World.md) · [Shapes](Shape.md)

`BodyHandle World::createBody(const BodySettings& settings)` registers one shape. A handle is an opaque value scoped to its creating world. `contains(BodyHandle) const` returns false for default, foreign and expired handles. `destroyBody(BodyHandle)` invalidates every copy of that handle. Reusing the slot does not revive it. Store authored properties for persistence.

## Initial state and contact material

| BodySettings field | Meaning |
| --- | --- |
| `shape`, `pose` | Required shared shape and its initial origin in domain coordinates. |
| `motion` | `Motion::Static` by default. `Kinematic` follows targets. `Dynamic` responds to gravity, impulses and contacts. Moving shapes must support motion. |
| `linearVelocity`, `angularVelocity` | Initially zero. Center-of-mass velocity in m/s and angular velocity in rad/s, expressed in domain axes. Initial speeds must fit solver limits. |
| `mass` | `Mass{kg}` or `Density{kgPerCubicMetre}`, default `Density{1000}`. Moving bodies require a positive finite result. The solver calculates inertia. |
| `friction`, `restitution` | Default 0.5 and 0. Friction must be finite and nonnegative. Restitution ranges from 0 to 1. One pair applies to the whole body. |
| `linearDamping`, `angularDamping` | Both default to 0.05 and accept 0 through 1. |
| `allowSleep` | Defaults to true. A resting dynamic body may become inactive. |

Density multiplies solid volume. Compound volumes add, including overlaps. Use explicit mass when overlap would distort the intended weight. Scene [rigid bodies](../scene/RigidBodyComponent.md) default to an explicit 1 kg.

## World operations

- `ShapePtr shape(BodyHandle) const` returns a shared reference. `BodyState state(BodyHandle) const` returns `pose`, `linearVelocity`, `angularVelocity` and `active`. The pose describes the shape origin. A sleeping body still has a valid handle.
- `setPose(BodyHandle, const Pose&)` sets an immediate pose. `setKinematicTarget(BodyHandle, const Pose&)` drives a kinematic body to the target over one step. Read its solved velocity after the step. Supply another target before the next step or the drive stops.
- `applyImpulse(BodyHandle, glm::vec3)` supplies a center-of-mass impulse in N·s. `setAwake(BodyHandle, bool)` activates or deactivates the body. Both require dynamic motion.
- Use [domain transfer](../../architecture/physics.md#transfers) when changing frames in Composer. Each world has its own registrations.
