# UIInteractionComponent

[Public header](../../../lib/include/bg2e/scene/UIInteractionComponent.hpp) · [Scene type `UIInteraction`](../db/DrawableSceneFormat.md#physics-components) · [Composer walkthrough](../../apps/composer/simulation.md#build-an-interaction-station)

`bg2e::scene::UIInteractionComponent` is a final [TriggerBaseComponent](TriggerBaseComponent.md)
that gives the active player control of [3D panels](UserInterfaceComponent.md)
during simulation. It owns a box sensor, accepts all nonzero visitor masks and
keeps its transitions private. A separate [TriggerComponent](TriggerComponent.md)
can share the node. Editing shows the screens without taking control.

## Configure a station

| Getter and setter | Initial value | Behavior |
| --- | --- | --- |
| `size()`, `setSize(glm::vec3)` | (1, 2, 1) | Full positive local box dimensions. The center sets the eye position and local −Z sets the viewing direction. |
| `transitionSeconds()`, `setTransitionSeconds(float)` | 0.5 | Duration of each approach and return. Minimum 0.5 seconds. Changing it mid-transition preserves progress. |
| `freeLookKey()`, `setFreeLookKey(app::KeyEvent::Key)` | `KeyLeftAlt` | Left or right Alt, Shift, Control or Super, Space, A–Z or 0–9. Choose a key that does not interfere with typing. |

Invalid edits preserve the previous setting. Cloning and scene serialization
carry the configuration. Each simulation starts with no active station.

```cpp
auto station = std::make_shared<bg2e::scene::UIInteractionComponent>();
station->setSize(glm::vec3(1.5f, 2.0f, 1.5f));
station->setTransitionSeconds(0.8f);
station->setFreeLookKey(bg2e::app::KeyEvent::KeyLeftShift);
stationNode->addComponent(station);
```

## Activation and input

1. Place the station outside the player hierarchy in the same physics domain.
   The entering [character](CharacterControllerComponent.md) must be a direct
   child of the domain with a transform. The [active player](Scene.md#camera-and-player-selection)
   must be on that character or one of its descendants. The main camera must
   belong to the domain's subtree. Other visitors cannot take control.
2. On entry the station saves the poses, stops movement and releases the
   cursor. The character moves horizontally and turns while the camera moves
   independently to the box center. Keep the path free of obstacles. The
   transition does not sweep the capsule. Only one station can be active.
3. After arrival the nearest front-facing panel under the pointer receives
   input. Any panel in the scene within its update distance can participate.
   A focused text field can keep keyboard focus as the pointer moves. Holding
   the free look key suspends panel input. Releasing it keeps the new direction.
4. Escape starts the return from the current pose, even during approach.
   Wait for the return to finish before using simulation shortcuts. Leave the
   box and enter again to reactivate the station.

## Query or cancel

`static std::shared_ptr<UIInteractionComponent> active(const Scene&)` returns
the current station throughout both transitions, or an empty pointer when
inactive. Use `acceptsPanelInput() const` to distinguish the interactive phase
from transitions and free look.

```cpp
auto station = bg2e::scene::UIInteractionComponent::active(scene);
if (station && station->acceptsPanelInput())
{
    // The station can route input to an eligible panel.
}
```

`release() noexcept` ends interaction immediately at the current character
position and restores the camera's local pose or clears the view override.
Use Escape for an animated return to the entry position. Leaving the volume,
disabling the station, changing players or stopping simulation can cancel the
session. See [cursor ownership and pose restoration](../../architecture/physics.md#ui-interaction-stations).
