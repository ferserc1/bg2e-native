# FirstPersonControllerComponent

[Public header](../../../lib/include/bg2e/scene/FirstPersonControllerComponent.hpp) · [Scene type `FirstPersonController`](../db/DrawableSceneFormat.md#physics-components)

Attach to the [character root](CharacterControllerComponent.md). `Node* eyes() const` returns the single enabled direct camera child or throws `std::invalid_argument` on invalid placement. Give it a projection, positive Y, zero X and Z, unit scale and pitch only. Keep the camera inside the character's domain.

| Settings field | Default | Meaning |
| --- | --- | --- |
| `speed` | 3 | Positive walking speed in m/s |
| `sensitivity` | 0.12 | Positive degrees per relative mouse unit |
| `pitchLimit` | 85 | Symmetric limit in degrees, strictly between 0 and 90 |
| `jumpKey` | `JumpKey::Space` | Also accepts `JumpKey::E` and `JumpKey::J` |

Composer permits one enabled first-person visitor. The application maps captured input to yaw, pitch and [motion intent](../physics/Characters.md). The component stores the configuration. See the [keyboard and mouse walkthrough](../../apps/composer/simulation.md#walk-and-jump).
