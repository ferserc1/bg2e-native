# CharacterControllerComponent

[Public header](../../../lib/include/bg2e/scene/CharacterControllerComponent.hpp) · [Scene type `CharacterController`](../db/DrawableSceneFormat.md#physics-components)

Put this component at the feet of a direct child of a [domain](PhysicsDomainComponent.md). Use unit scale, translation and yaw. Provide exactly one enabled upright [capsule](ColliderComponent.md) on the root or a descendant outside the moving camera branch. Keep rigid bodies out of the character hierarchy. A 1.8 m capsule on the root needs offset (0, 0.9, 0) m.

`physics::CharacterSettings configuration() const` checks the hierarchy, resolves the scaled capsule and combines it with `maxSlopeDegrees` (45°, strictly between 0 and 90), `stepHeight` (0.3 m) and `jumpSpeed` (5 m/s). Step height and jump speed allow zero. Invalid placement raises `std::invalid_argument`.

An AI or other component can call `setDesiredVelocity(glm::vec2)` in domain-local XZ metres per second, `jump()` for a single request, or `stop()` to cancel movement and pending jumps. This interface works without a player or camera on the character.

The [virtual character](../physics/Characters.md) consumes planar velocity and jump intent. Add [FirstPersonControllerComponent](FirstPersonControllerComponent.md) on the same root for interactive control. The capsule participates through the character solver and must not be registered again as a static obstacle.

`Settings::triggerMask` defaults to `0xffffffffu`. Set **Trigger layers** in
Composer to choose which [sensors](TriggerBaseComponent.md#sensor-contract)
can detect this visitor. A zero mask disables overlap notifications for this
visitor while preserving physical collisions.
