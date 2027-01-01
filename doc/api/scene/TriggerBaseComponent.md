# TriggerBaseComponent

[Public header](../../../lib/include/bg2e/scene/TriggerBaseComponent.hpp) · [Simulation delegate](../physics/index.md) · [Component callbacks](Component.md#trigger-events)

Derive from `bg2e::scene::TriggerBaseComponent` when a component needs its own
overlap volume. The simulation tracks each sensor independently, even when two
different sensor types share a node. The base is abstract. Register the concrete
plugin type and implement its clone and persistence hooks as for any other
[component](Component.md).

For a light switch or another behavior that listens to an existing volume,
attach a [TriggerComponent](TriggerComponent.md) and override the ordinary
component callbacks instead. A [UIInteractionComponent](UIInteractionComponent.md)
already owns its box and can share the node with the light switch.

## Sensor contract

| Member | Contract |
| --- | --- |
| `ColliderComponent::Settings volume() const` | Required. Return one primitive in the owner's local coordinates. `Kind` aliases `ColliderComponent::Kind`. |
| `uint32_t triggerMask() const` | Required. Return the visitor layers this sensor detects. |
| `void onSensorEnter(std::weak_ptr<Node> other)` | Protected. Called once when this sensor starts tracking a visitor. |
| `void onSensorExit(std::weak_ptr<Node> other)` | Protected. Called when tracking ends. The weak pointer can already be expired. |
| `bool broadcastsTriggerEvents() const` | Protected. Defaults to `false`. Return `true` to also send the two-node callbacks on both sides. |

The nearest [physics domain](PhysicsDomainComponent.md) owns the sensor.
Eligible visitors are [rigid bodies](RigidBodyComponent.md) and
[characters](CharacterControllerComponent.md) in that domain on another node.
An overlap qualifies when `(triggerMask() & visitor.settings().triggerMask) != 0`.
A static collider alone cannot activate a sensor.

The simulation collects transitions during fixed steps and dispatches them after
the last step of the frame. An enter and an exit can arrive in one frame. The
sensor callback runs before any optional broadcast. The broadcast identifies
nodes only. Use the private callbacks to distinguish sensors on the same node.

## Plugin example

These members inside a derived component detect characters or bodies on layer
bit 2. The visitor must include that bit in its trigger layers.

```cpp
public:
    bg2e::scene::ColliderComponent::Settings volume() const override
    {
        bg2e::scene::ColliderComponent::Settings box;
        box.kind = Kind::Box;
        box.size = glm::vec3(2.0f, 1.0f, 1.0f);
        return box;
    }
    uint32_t triggerMask() const override
    {
        return 1u << 2;
    }

protected:
    void onSensorEnter(std::weak_ptr<bg2e::scene::Node> other) override
    {
        if (auto visitor = other.lock())
        {
            ++_entries;
        }
    }

private:
    unsigned _entries = 0;
```

Include `<bg2e/scene/TriggerBaseComponent.hpp>` and use the engine's
`<bg2e/math/glm.hpp>` for GLM. The [physics probe](../../../tests/physics/world.cpp) exercises a private sensor alongside a conventional trigger.

## Volume constraints

Keep dimensions finite and positive. Boxes use
full dimensions. Spheres and capsules require uniform scale. Cylinders require
equal X and Z scales. Capsule height includes both caps and must be at least
twice the radius. Avoid shear and singular transforms. The inherited
`collectDependencyIssues()` reports invalid placement or volume as
`physics.trigger`. Call the base implementation if adding plugin diagnostics.
