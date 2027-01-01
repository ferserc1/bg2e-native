# FirstPersonControllerComponent

[Public header](../../../lib/include/bg2e/scene/FirstPersonControllerComponent.hpp) · [Scene type `FirstPersonController`](../db/DrawableSceneFormat.md#physics-components)

Attach to the [character root](CharacterControllerComponent.md). The inherited `camera()` searches the owner and its enabled descendants in depth-first order for a camera with a projection. `eyes()` returns its node, or null when the character uses an external view. For independent pitch, place a camera on a child with a transform at eye height.

| Settings field | Default | Meaning |
| --- | --- | --- |
| `speed` | 3 | Positive walking speed in m/s |
| `sensitivity` | 0.12 | Positive degrees per relative mouse unit |
| `pitchLimit` | 85 | Symmetric limit in degrees, strictly between 0 and 90 |
| `jumpKey` | `JumpKey::Space` | Also accepts `JumpKey::E` and `JumpKey::J` |

The camera lookup caches the result per player subtree. Changes in membership, component placement or enabled state invalidate that result. A camera awaiting its projection is rechecked on subsequent lookups.

The active FPS requests relative motion from `simulationStarted()` and when selected later through `activated()`. Other components can supersede that request. The controller clears its transient state in `simulationStopped()`. Losing capture clears movement and pending jumps. The active player maps scene input to yaw, pitch and [motion intent](../physics/Characters.md). Switching players releases capture and clears held input. An active [UI interaction station](UIInteractionComponent.md) takes over input until the player returns or the station releases control. See the [keyboard and mouse walkthrough](../../apps/composer/simulation.md#walk-and-jump).
