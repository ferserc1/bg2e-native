# ColliderComponent

[Public header](../../../lib/include/bg2e/scene/ColliderComponent.hpp) · [Scene type `Collider`](../db/DrawableSceneFormat.md#physics-components)

`PhysicsDomainComponent* domain() const` and `RigidBodyComponent* bodyOwner() const` resolve ownership from the node upward. The nearest domain ends the search for a body. A null body owner can mean a static piece or a [character capsule](CharacterControllerComponent.md). An active simulation piece needs a domain.

| Settings field | Default and interpretation |
| --- | --- |
| `kind` | `Kind::Box`. Other choices are `Sphere`, `Capsule`, `Cylinder`, `ConvexHull` and `TriangleMesh`. |
| `size` | Full positive box dimensions (1, 1, 1) m. |
| `radius`, `height` | 0.5 m and 2 m. The capsule height includes both caps. Cylinder and capsule axes are Y. |
| `offset`, `rotation` | Zero translation in metres and XYZ Euler angles in degrees, relative to the node. |
| `friction`, `restitution` | 0.5 and 0 for standalone static pieces. A rigid body supplies its own [material](../physics/Bodies.md). |

The **Restitution** slider in the collider inspector selects a value from 0 to 1 for standalone static colliders.

`glm::mat4 relativeMatrix() const` expresses the piece in the unscaled body frame or domain frame. `physics::ShapePart buildPart(const physics::Runtime& runtime) const` resolves shape and local pose. Keep primitive axes orthogonal. Sphere and capsule need uniform scale, cylinder needs equal X and Z scales.

`bool usesMesh() const` identifies hulls and meshes. `bakedSurface() const` returns a `const std::shared_ptr<const physics::TriangleMesh>&`. A [builder](GeometryBuilderComponent.md) can supply this immutable local surface independently of any visual. Otherwise use the same node's indexed CPU geometry. Submesh transforms contribute to the points. Mesh baking handles affine transforms and reverses winding under reflection. Triangle meshes require static placement. See [geometry resolution](../../../lib/src/bg2e/scene/ColliderGeometry.cpp) and [outlines](../manipulation/reference.md#collider-outlines).
