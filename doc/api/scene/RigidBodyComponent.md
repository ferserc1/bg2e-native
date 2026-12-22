# RigidBodyComponent

[Public header](../../../lib/include/bg2e/scene/RigidBodyComponent.hpp) · [Scene type `RigidBody`](../db/DrawableSceneFormat.md#physics-components)

Place a moving root directly under a [domain](PhysicsDomainComponent.md). Include at least one enabled [collider](ColliderComponent.md) on the root or its descendants. Nested domains start a separate collection. Multiple pieces form one [compound](../physics/Shape.md). For a static floor use a collider alone.

- `Settings::mode` defaults to `Mode::Dynamic`. Choose `Mode::Kinematic` for a driven platform. Both require moving-compatible geometry.
- `motionQuality` defaults to `physics::MotionQuality::Discrete`. Choose `LinearCast` to enable CCD for a dynamic body, such as a fast projectile. The inspector exposes both options under **Motion quality**. Scenes created before this field was introduced default to discrete detection.
- `useDensity` defaults to false. `mass` defaults to 1 kg and `density` to 1000 kg/m³. Keep both finite and positive.
- `linearVelocity` and `angularVelocity` are initial domain vectors in m/s and rad/s, initially zero. `friction`, `restitution`, `linearDamping`, `angularDamping` and `allowSleep` follow the [body defaults](../physics/Bodies.md).
- The **Restitution** inspector slider selects a value from 0 to 1 for the whole rigid body, controlling elasticity during impacts.

`Frame frame() const` separates the local transform into `physics::Pose pose` and `glm::vec3 scale`. Avoid shear. `physics::BodySettings bodySettings() const` maps motion and material. Supply the frame pose and assembled shape before calling `World::createBody`. The engine handles this in [SimulationBody](../../../lib/src/bg2e/physics/SimulationBody.cpp).
