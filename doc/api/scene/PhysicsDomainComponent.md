# PhysicsDomainComponent

[Public header](../../../lib/include/bg2e/scene/PhysicsDomainComponent.hpp) · [Scene type `PhysicsDomain`](../db/DrawableSceneFormat.md#physics-components)

One enabled domain establishes an independent [World](../physics/World.md) in Composer Simulation. The nearest domain owns the subtree up to the next domain boundary. Objects in overlapping domains cannot collide.

- `const glm::vec3& gravity() const` and `void setGravity(const glm::vec3& gravity)` use finite domain-local acceleration in m/s². Default gravity is (0, −9.8, 0).
- `float suspensionDistance() const` and `void setSuspensionDistance(float metres)` use a finite nonnegative radius from the domain origin. Zero disables suspension. See [scheduling](../../architecture/physics.md#scheduling).
- `UpdateFrequency updateFrequency() const` and `void setUpdateFrequency(UpdateFrequency frequency)` configure the domain's fixed physics rate. The inspector offers 30, 60, 120 and 240 Hz (`Hz30`, `Hz60`, `Hz120`, `Hz240`). The default is 60 Hz, including for older scenes. The rate is applied when the simulation world is created.
- `std::string frameError() const` returns an empty string on success. Use translation and rotation throughout the ancestry. Scale, reflection or shear invalidates the frame. Put size adjustments on the objects inside it.

Place [bodies](RigidBodyComponent.md) at any descendant level within their nearest domain. Prefer translation and rotation on intervening nodes. Place [characters](CharacterControllerComponent.md) directly below the domain. A [collider](ColliderComponent.md) without a moving owner can supply a floor. See the [implementation](../../../lib/src/bg2e/scene/PhysicsDomainComponent.cpp).

## Finding a domain and converting coordinates

On Node and Component, `physicsDomain()` searches from the current node through its ancestors for the nearest PhysicsDomainComponent. `physicsDomainNode()` returns its owner. Both return null outside a domain. The `rigidBody()`, `collider()` and `trigger()` shortcuts inspect only the current node. `trigger()` selects only the [conventional trigger](TriggerComponent.md). Each [sensor](TriggerBaseComponent.md) resolves its domain independently. All Component shortcuts return null on a detached component.

Conversions work in editing and playback. Pass a live node in the same tree as the domain. The source can lie in another branch. A null source, detached domain component or unrelated tree raises `std::invalid_argument`.

| Domain method | Result in domain coordinates |
|---|---|
| `relativeMatrix(node)` | Complete local-to-domain transformation including scale |
| `relativeRigidMatrix(node)` | Translation and orthonormal orientation. Keeps the transformed +Z direction, uses +Y to resolve roll and rejects singular or reflected bases. |
| `relativePosition(node)`, `relativePosition(node, point)` | Source origin or a source-local point, including scale and translation |
| `relativeDirection(node, direction)` | Unit direction from the rigid orientation, or zero for zero input |
| `relativeVector(node, vector)` | Rotated vector with its original magnitude, suitable for velocities, impulses and forces |
| `forwardVector(node)`, `rightVector(node)`, `upVector(node)` | Unit directions corresponding to local +Z, +X and +Y |

For example, a moving platform may emit particles with an initial local velocity. The emitter can have any number of intermediate parents.

```cpp
if (auto* domain = physicsDomain())
{
    auto origin = domain->relativePosition(ownerNode());
    auto velocity = domain->relativeVector(ownerNode(), glm::vec3(0, 3, 0));
    emitParticles(origin, velocity);
}
```

Here `emitParticles` consumes domain coordinates. Moving the domain in the scene leaves both values unchanged.
