# PhysicsDomainComponent

[Public header](../../../lib/include/bg2e/scene/PhysicsDomainComponent.hpp) · [Scene type `PhysicsDomain`](../db/DrawableSceneFormat.md#physics-components)

One enabled domain establishes an independent [World](../physics/World.md) in Composer Simulation. The nearest domain owns the subtree up to the next domain boundary. Objects in overlapping domains cannot collide.

- `const glm::vec3& gravity() const` and `void setGravity(const glm::vec3& gravity)` use finite domain-local acceleration in m/s². Default gravity is (0, −9.8, 0).
- `float suspensionDistance() const` and `void setSuspensionDistance(float metres)` use a finite nonnegative radius from the domain origin. Zero disables suspension. See [scheduling](../../architecture/physics.md#scheduling).
- `std::string frameError() const` returns an empty string on success. Use translation and rotation throughout the ancestry. Scale, reflection or shear invalidates the frame. Put size adjustments on the objects inside it.

Place [bodies](RigidBodyComponent.md) and [characters](CharacterControllerComponent.md) directly below the domain. A [collider](ColliderComponent.md) without a moving owner can supply a floor. See the [implementation](../../../lib/src/bg2e/scene/PhysicsDomainComponent.cpp).
