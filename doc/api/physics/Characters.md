# Virtual characters

[Public header](../../../lib/include/bg2e/physics/all.hpp) · [World](World.md) · [First-person input](../scene/FirstPersonControllerComponent.md)

`World::createCharacter(const CharacterSettings& settings, glm::dvec3 feet, glm::vec3 velocity = glm::vec3(0))` returns a world-owned registration identified by `CharacterHandle`. The capsule stands along domain +Y with its bottom at the supplied feet. Initial velocity is in domain axes. `destroyCharacter(CharacterHandle)` invalidates the registration. Foreign and expired handles are rejected.

| CharacterSettings field | Default | Valid values |
| --- | --- | --- |
| `capsule` | `{0.3f, 1.8f}` | Radius and total height in metres, subject to [capsule rules](Shape.md) |
| `maxSlopeDegrees` | 45 | Greater than 0 and less than 90 |
| `stepHeight` | 0.3 m | Finite and nonnegative. Zero disables step-up and floor sticking. |
| `jumpSpeed` | 5 m/s | Finite and nonnegative. Zero removes the added launch speed. |

## Drive a character

`setCharacterIntent(CharacterHandle, CharacterIntent)` accepts planar velocity in m/s. The two components map to X and Z. The latest velocity persists until replaced. A true `jump` latches one request until the next solve. Send it on the press edge. An unsupported request is consumed even if the actor lands shortly afterward.

```cpp
// With an existing physics::World named world and a floor at Y = 0.
const auto actor = world.createCharacter({}, {0, 0, 0});
world.setCharacterIntent(actor, {{0, -2}, true});
world.step();
const auto sample = world.characterState(actor);
world.setCharacterIntent(actor, {});
```

`CharacterState characterState(CharacterHandle) const` returns `feet`, `velocity`, `supportVelocity` and `grounded`. Use feet for the resolved pose. Only walkable support counts as grounded. Unsupported samples report zero support velocity. The solver integrates gravity and carries moving-ground velocity into flight once. Do not add platform velocity again to the input.

`teleportCharacter(CharacterHandle, glm::dvec3 feet)` changes position immediately, clears intent and momentum and refreshes contacts. Choose an unobstructed destination. For a scene binding see [CharacterControllerComponent](../scene/CharacterControllerComponent.md).
