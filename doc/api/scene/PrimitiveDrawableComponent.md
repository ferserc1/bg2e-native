# PrimitiveDrawableComponent

Include `<bg2e/scene/PrimitiveDrawableComponent.hpp>`. The component owns
private geometry and implements `bg2e::scene::DrawableRenderComponent`.
Find it with `node->getComponent<PrimitiveDrawableComponent>()` or use
`node->drawableRender()` for rendering, bounds, picking and mesh colliders.

```cpp
using namespace bg2e::scene;
PrimitiveParameters shape;
shape.type = PrimitiveType::Cylinder;
shape.radius = 0.25f;
shape.height = 2.0f;
shape.slices = 64;
auto primitive = std::make_shared<PrimitiveDrawableComponent>(shape);
node->addComponent(primitive);
```

## Shape and appearance

Use `primitiveType()`, `setPrimitiveType()` and the corresponding getter
and setter for each field. For related changes, copy `parameters()` and
call `setParameters()` once. The default type is Cube. All types support
`invertFaces` (default false), which reverses triangle winding.

| Type and JSON value | Fields and defaults | Submesh order |
|---|---|---|
| Cube / `cube` | width 1, height 1, depth 1 | front, back, right, left, bottom, top |
| Plane / `plane` | width 1, depth 1 | surface |
| Sphere / `sphere` | radius 0.5, longitudes 32, latitudes 16 | surface |
| Cone / `cone` | radius 0.5, height 1, slices 32 | base, body |
| Cylinder / `cylinder` | radius 0.5, height 1, slices 32 | top, bottom, body |
| Torus / `torus` | majorRadius 0.4, minorRadius 0.15, majorSegments 32, minorSegments 16 | surface |

Dimensions must be finite and positive. The minor radius must fit within
the major radius. Use at least three angular divisions and at least two
latitudes. To bound allocations, the sphere and torus grids each allow
up to 1,048,576 cells. Slices are limited to 262,144. A rejected setter
returns false and retains the previous definition. Inactive fields persist
in memory and do not trigger geometry updates.

The component requires exclusive scene geometry. Use separate nodes for
other drawables, text and geometry builders. Runtime editor overlays can
coexist. Changing type maps appearances by the original geometric roles
even after renaming a face. New roles inherit the first material. Recheck
lightmaps after geometry changes.

## Resources

Before GPU load, setters publish CPU geometry immediately. After load,
setters stage the new parameters. The standard draw loop coalesces changes
at a stopped resource boundary. Custom loops should call
`prepareResources(engine)` there, before queue extraction. A true return
means new resources were published. A failed update keeps the last usable
geometry and leaves `resourcesDirty()` true. Call the instance method to
retry or submit another valid edit. Call `releaseResources()` with producers
stopped before switching engines. Updates may wait for the GPU and rebuild
ray tracing acceleration structures.

## Scene format

The registered type is `PrimitiveDrawable`. The shape name and active fields
are stored directly on the component. A minimal representation is

```json
{
  "type": "PrimitiveDrawable",
  "primitive": "sphere",
  "radius": 0.75,
  "longitudes": 32,
  "latitudes": 16,
  "invertFaces": false
}
```

Full saves also store `transform`, `rayTracingEnabled` and an ordered
`submeshes` array with `name`, `group`, `visible`, local `transform`
and embedded `material`. Complete scene and prefab saves package material
images. No model file is needed. Composer's **Drawable > Convert to Drawable**
creates an independent model owner suitable for mesh editing and export.
