# TriggerComponent

[Public header](../../../lib/include/bg2e/scene/TriggerComponent.hpp) · [Scene type `Trigger`](../db/DrawableSceneFormat.md#physics-components) · [Base class](TriggerBaseComponent.md)

`bg2e::scene::TriggerComponent` is the final, general-purpose sensor that
broadcasts overlap events to components on both nodes. Existing scenes, the
`TriggerComponent::Kind` alias, `Settings`, and the `Node::trigger()` and
`Component::trigger()` shortcuts retain their meaning. The shortcuts find only
the conventional trigger on the current node. To find a station on the same
node, use `getComponent<UIInteractionComponent>()`.

## Configure the volume

Copy the value returned by `const Settings& settings() const`, edit the copy
and pass it to `setSettings(const Settings&)`. This example accepts visitors
on either of the two lowest layer bits.

```cpp
auto trigger = std::make_shared<bg2e::scene::TriggerComponent>();
auto settings = trigger->settings();
settings.size = glm::vec3(2.0f, 2.0f, 1.0f);
settings.triggerMask = 0x00000003u;
trigger->setSettings(settings);
node->addComponent(trigger);
```

| Settings field | Default | Meaning |
| --- | --- | --- |
| `kind` | `Kind::Box` | Box, sphere, capsule or cylinder. Mesh and hull kinds are unsupported. |
| `size` | (1, 1, 1) | Full local box dimensions in metres. |
| `radius`, `height` | 0.5, 2 | Radius for round volumes and total height for Y-axis capsules and cylinders. |
| `offset`, `rotation` | (0, 0, 0) each | Local translation in metres and XYZ Euler angles in degrees. |
| `triggerMask` | `0xffffffffu` | **Detected layers** in Composer. Zero disables detection. |

`Settings::volume()` and the component's `volume()` return the shape as
`ColliderComponent::Settings`. Read the filter separately with `triggerMask()`.
`geometry(physics::Pose& domainPose) const` returns the scaled
`physics::Geometry` and writes the domain-relative pose. Resolve geometry
after attachment to a valid domain. See [volume constraints](TriggerBaseComponent.md#volume-constraints).

## Receive events

Override `Component::onTriggerEnter(self, other)` and
`Component::onTriggerExit(self, other)` in a behavior on either node.
Both parameters are weak node references. The receiver's node always comes
first. See the [callback example](Component.md#trigger-events).

To add a separate sensor to the same node, derive a different component from
[TriggerBaseComponent](TriggerBaseComponent.md). Its private transitions leave
this trigger's broadcasts independent. For example, a larger trigger can turn
on a lamp before the player reaches a smaller [interaction station](UIInteractionComponent.md).
