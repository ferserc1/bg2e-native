# RigidBodyComponent

[Public header](../../../lib/include/bg2e/scene/RigidBodyComponent.hpp) · [Scene type `RigidBody`](../db/DrawableSceneFormat.md#physics-components)

Place a moving root directly under a [domain](PhysicsDomainComponent.md). Include at least one enabled [collider](ColliderComponent.md) on the root or its descendants. Nested domains start a separate collection. Multiple pieces form one [compound](../physics/Shape.md). For a static floor use a collider alone.

- `Settings::mode` defaults to `Mode::Dynamic`. Choose `Mode::Kinematic` for a driven platform. Both require moving-compatible geometry.
- `useDensity` defaults to false. `mass` defaults to 1 kg and `density` to 1000 kg/m³. Keep both finite and positive.
- `linearVelocity` and `angularVelocity` are initial domain vectors in m/s and rad/s, initially zero. `friction`, `restitution`, `linearDamping`, `angularDamping` and `allowSleep` follow the [body defaults](../physics/Bodies.md).

`Frame frame() const` separates the local transform into `physics::Pose pose` and `glm::vec3 scale`. Avoid shear. `physics::BodySettings bodySettings() const` maps motion and material. Supply the frame pose and assembled shape before calling `World::createBody`. Composer handles this in [SimulationBody](../../../apps/bg2e_composer/src/SimulationBody.cpp).
