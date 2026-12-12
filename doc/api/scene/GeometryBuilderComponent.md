# GeometryBuilderComponent

Header `<bg2e/scene/GeometryBuilderComponent.hpp>`. The component retains the editable `geobuild::Recipe` and `geobuild::SavedSurfaceGroups` for its node. `recipe()` and `surfaceGroups()` expose the confirmed values. `outputOwner()` returns the generated drawable when owned. `colliderOutput()` returns the generated [collider](ColliderComponent.md). Both are nullable pointers to const components. `recipeDiagnostic()` reports an unavailable authored recipe while allowing baked geometry to remain usable.

Attach the builder to a new node before publishing its first output. The same node can hold a transform and at most one ordinary drawable owner. Builder placement rejects specialized drawable components and adding a new builder to a node that already owns baked geometry. Scene loading and cloning can restore an existing builder/owner pair.

```cpp
[[nodiscard]] draw::DrawableCacheDiagnostic publish(
    geobuild::Recipe recipe,
    const geobuild::SurfaceVertices& surface,
    const geobuild::SurfaceGroups& groups,
    draw::Engine& engine);

[[nodiscard]] draw::DrawableCacheDiagnostic publish(
    geobuild::Recipe recipe,
    const geobuild::SurfaceVertices& surface,
    const geobuild::SurfaceGroups& groups,
    Destination destination, Collision collision,
    draw::Engine* engine = nullptr);
```

The first overload publishes a drawable. The second selects `Destination::Drawable`, `Destination::Collider` or `Destination::Both`. Choose `Collision::TriangleMesh` for static surfaces or `Collision::ConvexHull` for moving shapes. `destination() const` and `collision() const` return the confirmed choices. Collider-only publication can omit the engine unless it retires a live drawable. A manual collider prevents claiming its slot. Only generated components are removed on an empty publication or destination change. Active instances, jobs and frame uses can block drawable retirement.

Call on an attached builder at a stopped graphics resource-update boundary with frame producers stopped. Prepare the surface and group assignments from the supplied recipe's same evaluated revision. For a material-only edit, reuse the baked vertices and their triangle order. Check `diagnostic.ok()` before updating application state.

- A first nonempty visual publication installs an ordinary drawable owner. Replacing a nonempty output preserves the resident resource handle and prepares instance appearances before exchanging the geometry.
- Existing owner materials and instance overrides follow output slot index. Surplus instance slots are truncated, and added slots start with the new owner's defaults. Matching slot counts retain appearance by index.
- A valid empty result records the recipe without visible output. Removing an existing owner is rejected while instances still reference it, including unresolved references to that owner.
- An unsuccessful publication retains the previous authored definition and output. Application-level save orchestration is separate from this call.

The component serializes versioned authored data alongside the selected outputs. Reopening uses the packaged visual resources and inline collision surface. Reevaluation is explicit. See the [scene format](../db/DrawableSceneFormat.md#geometry-builder), [geometry builder architecture](../../architecture/geometry_builder.md) and [Composer workflow](../../apps/composer/volume.md).
