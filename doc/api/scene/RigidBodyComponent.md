# RigidBodyComponent

[Public header](../../../lib/include/bg2e/scene/RigidBodyComponent.hpp) · [Scene type `RigidBody`](../db/DrawableSceneFormat.md#physics-components)

Place a moving root at any descendant level of a [domain](PhysicsDomainComponent.md). The nearest ancestor domain owns the body. Prefer translation and rotation without scaling on intermediate ancestors to avoid shear, especially when combining non-uniform scale with rotation. The body itself may use scale compatible with its colliders. Include at least one enabled [collider](ColliderComponent.md) on the root or its descendants. Descendant rigid bodies own their own colliders, and nested domains start a separate collection. Multiple pieces form one [compound](../physics/Shape.md). For a static floor use a collider alone.

- `Settings::mode` defaults to `Mode::Dynamic`. Choose `Mode::Kinematic` for a driven platform. Both require moving-compatible geometry.
- `motionQuality` defaults to `physics::MotionQuality::Discrete`. Choose `LinearCast` to enable CCD for a dynamic body, such as a fast projectile. The inspector exposes both options under **Motion quality**. Scenes created before this field was introduced default to discrete detection.
- `useDensity` defaults to false. `mass` defaults to 1 kg and `density` to 1000 kg/m³. Keep both finite and positive.
- `linearVelocity` and `angularVelocity` are initial domain vectors in m/s and rad/s, initially zero. `friction`, `restitution`, `linearDamping`, `angularDamping` and `allowSleep` follow the [body defaults](../physics/Bodies.md).
- The **Restitution** inspector slider selects a value from 0 to 1 for the whole rigid body, controlling elasticity during impacts.

`Frame frame() const` separates the accumulated domain-relative transform into `physics::Pose pose` and `glm::vec3 scale`. Avoid shear. `physics::BodySettings bodySettings() const` maps motion and material. Supply the frame pose and assembled shape before calling `World::createBody`. The engine handles this in [SimulationBody](../../../lib/src/bg2e/physics/SimulationBody.cpp).

Dynamic poses are written back relative to the immediate parent, so moving a grouping node does not apply additional motion to a solved body. Kinematic targets follow the accumulated transforms. A runtime transfer moves one body to the destination domain as its direct child. Transfer independent descendant bodies in the same domain first.

`Settings::triggerMask` defaults to `0xffffffffu`. Set **Trigger layers** in
Composer to choose which [sensors](TriggerBaseComponent.md#sensor-contract)
can detect this visitor. A zero mask disables overlap notifications for this
visitor while preserving physical collisions.
