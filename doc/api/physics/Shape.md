# Shape and Geometry

[Public header](../../../lib/include/bg2e/physics/all.hpp) · [Runtime](World.md) · [Bodies](Bodies.md)

`Runtime::createShape` returns `ShapePtr`, a `std::shared_ptr<const Shape>`. Keep a reference to reuse geometry across bodies and independent worlds. `const Geometry& geometry() const` exposes the retained input variant for the shape's lifetime. `bool staticOnly() const` indicates whether moving bodies must reject the shape.

| Geometry alternative | Local definition |
| --- | --- |
| `Box` | `glm::vec3 size` gives full X, Y and Z dimensions. |
| `Sphere` | `float radius` |
| `Capsule` | `float radius, height` along Y. Total height includes the two caps and must be at least twice the radius. |
| `Cylinder` | `float radius, height` along Y. Height spans the two flat ends. |
| `ConvexHull` | `std::vector<glm::vec3> points` with at least four points forming a solid. Concavities are filled. |
| `TriangleMesh` | `vertices` are local `glm::vec3` points. `triangles` are counterclockwise `glm::uvec3` index triples. Faces are single-sided and static only. |
| `Compound` | A nonempty `std::vector<ShapePart>`. Each part supplies a non-null `shape` and a `Pose localPose` relative to the body origin. |

Use positive finite dimensions and finite points. Empty meshes, invalid indices, degenerate or duplicate triangles and invalid solids fail construction. A static-only child makes the compound static only. Scale geometry before construction. A pose carries translation and rotation.

## Two pieces, one origin

With an existing `Runtime runtime` and `using namespace bg2e::physics`, the following creates a symmetric pair of spheres. Both parts share one allocation.

```cpp
auto end = runtime.createShape(Sphere{0.2f});
Compound parts;
parts.push_back({end, Pose{{-0.5, 0, 0}}});
parts.push_back({end, Pose{{ 0.5, 0, 0}}});
auto pair = runtime.createShape(parts);
```

A body reports the chosen origin even when the center of mass is offset. For automatic shape construction from scene nodes see [ColliderComponent](../scene/ColliderComponent.md).
