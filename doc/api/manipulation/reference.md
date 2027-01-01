# Manipulation API reference

**Headers:** `<bg2e/manipulation/SelectionManager.hpp>`,
`<bg2e/manipulation/GizmoComponent.hpp>`,
`<bg2e/manipulation/GizmoAndSelectionRenderer.hpp>`

See the [module overview](index.md) for resource lifetime boundaries.

## SelectionManager

Construct with `draw::Engine*`, then call `init()` (CPU selection needs no GPU
allocation; picking requires a live device at a stopped boundary). The manager owns the
selection state; selected objects are represented by weak, typed
`SelectionItem`s, so selection does not keep scene objects alive.

Common operations include:

```cpp
selection->setMultiSelectionEnabled(true);
selection->setClearSelectionOnEmptyPick(true);
selection->setPickPixelScale(0.7f, 0.7f); // drawable pixels per logical input unit
selection->pick(scene, logicalX, logicalY, additive);
selection->selectedItems();
selection->deselect();
selection->refreshSelection(); // after scene removal/replacement
```

`setPickPixelScale(x, y)` must match the relationship between input viewport
units and pixels in the picking image. For a 70% image from logical window
dimensions, use `(0.7, 0.7)`. A Retina logical-to-physical ratio may require a
different value when picking against physical pixels. Configure this before
calling `pick`; there is no implicit relationship with renderer resolution or
upscaler jitter.

### Draw picking

The picker extracts the visible render queue, assigns temporary
submission-local IDs, renders an RGBA8 ID image with D32 depth, and synchronously
reads back the requested pixel. These temporary IDs are not persistent
`SelectableComponent` IDs and must not be used for TLAS ordering or saved
identity. Calls require a stopped scene/frame producer boundary and must happen
outside command recording. Empty/out-of-range/disabled-root cases return false.
Texture alpha is not evaluated, so cutout holes remain pickable as geometry.

The viewport uses top-left logical coordinates. Scale after subtracting the
viewport origin; image dimensions are the rounded-up scaled viewport dimensions.
The draw example configures the same fixed 0.7 factor in renderer resolution
and `setPickPixelScale()` during delegate initialization. Its camera viewport
and input coordinates are logical, so on Retina those image extents can differ.

### Input capture

`mouseButtonDown`, `mouseMove` and `mouseButtonUp` integrate gizmo transforms
with application input. A `true` return from the input methods means scene
events may be propagated to camera controllers; a captured transform gesture
must remain inside the manager until release. `sceneInputBlocked()` reports
active gizmo capture. Click policy can be implemented by the application; the
example uses left-button down/up within ±2 logical pixels to pick and otherwise
forwards the gesture to the scene graph. Right drag pans and middle drag zooms
through `OrbitCameraController`.

## GizmoComponent

Attach a `GizmoComponent` to the same scene node as the component it represents.
For orbit cameras, keep `TransformComponent`, `OrbitCameraComponent` and
`CameraComponent` on that same node so the controller's transform is the camera
transform. Gizmos are runtime-only; their `clone()` creates a fresh transient
component. In non-`MainLoop` integrations, call `synchronizeResources()` at a
stopped scene boundary and clean up draw resources before device teardown.

The transform-gizmo facet is shown only for the current transform node and
requires a `TransformComponent`. `setCurrentTransform(node)` changes the one
visible transform gizmo. Visibility/scales and handle types can be queried or
configured through the static helpers declared by the header.

## Linear snapping

Header `<bg2e/math/linear_snapping.hpp>`. `LinearSnapSettings` defaults to
disabled, Relative mode and a step of 0.05 scene units. A valid step is finite
and positive. `LinearSnapGesture` captures the settings once and evaluates
each signed displacement from the gesture baseline.

- Relative mode rounds `delta / step` and scales back to scene units.
- Absolute mode quantizes `startWorldCoordinate + delta` on the world grid
  and returns the corresponding displacement. A nonaligned dimension axis
  keeps its unsnapped displacement.
- Disabled or invalid settings keep the input displacement.

Call `SelectionManager::setLinearSnapSettings(settings)` to supply settings to
selected scene gizmos, or `GizmoComponent::setLinearSnapSettings(settings)`
for a tool-owned gizmo. Invalid settings are ignored. The gizmo captures the
settings and axis mapping when a drag starts. Absolute translation uses
world-aligned handles. Use `transformHandleMatrix(localFrame, handle, worldFrame)`
consistently for drawing and picking: translation facets use the world frame
supplied by the caller and other facets use the local frame.
`worldAlignedTranslation()` reports the active translation alignment, or
the idle absolute-mode policy. Volume dimensions use the same snap rule
through [DimensionGesture](../geobuild/index.md#viewport-queries-and-dimensions).

## Overlay

`GizmoAndSelectionRenderer` is an optional `draw::pipeline::OverlayPass` supplied through
`RendererConfiguration::overlays`. It draws selection highlights and gizmos
after scene rendering. Retain the pass in the renderer configuration and
release gizmo resources before the draw engine is destroyed.

SelectionItem::mesh/lockMesh()/meshPtr() and SelectionManager::selectedMesh()
address draw::Drawable only. Locks validate node/component membership, resource
identity, submesh count and pick identifiers. Replacement invalidates stale items.
GizmoComponent::transformDrawable() returns its instance-owned draw resource;
cleanupDrawResources releases resources before device teardown.

### Collider outlines

`GizmoAndSelectionRenderer::setCollidersEnabled(bool)` opts into strokes for enabled colliders. The default is off. `setColliderThickness(int)` clamps to 1–8 output pixels, initially 1. `setColliderColor(const glm::vec4&)` requires finite RGBA channels in [0, 1], initially cyan (0, 1, 1, 1). Read back with `getColliderThickness()` and `getColliderColor()`. Zero alpha skips drawing.

The overlay draws each [sensor volume](../scene/TriggerBaseComponent.md) independently. An [interaction station](../scene/UIInteractionComponent.md) adds a screen marker on the local −Z face. The overlay includes collider-only nodes independently of selection and gizmo visibility. Hull and mesh strokes show oriented local bounds. The strokes have no pick IDs. See the [draw path](../../architecture/MainLoop_render_draw_gpu.md#collider-outlines) and [preferences](../ui/Settings_Windows.md#collider-outlines).

### Selection highlight modes

The default mesh overlay draws wireframe edges with per-submesh colors derived
from material albedo. `setLineIntensity(float)` controls their opacity and
`getLineIntensity()` returns the configured intensity. The default is 0.8.
Composer uses zero intensity for its disabled state.

Call `setOutlineEnabled(true)` to use the outline. Calling it with `false`
returns to the mesh overlay and its configured intensity. Use
`setOutlineThickness(int)` and `getOutlineThickness()` to configure the
thickness in output pixels. The setter clamps to 1–8 and the default is 1.
Use `setOutlineColor(const glm::vec4&)` and `getOutlineColor()` to configure
one RGBA color for the entire outline. The default is
`{1.0f, 0.65f, 0.15f, 1.0f}`.

The outline renders selected submesh pick IDs to an output-sized RGBA8
attachment with unjittered camera matrices. The GLSL and Metal edge filters
mark the outer boundary of the combined selection. Touching selected
submeshes share a silhouette. Unselected geometry does not occlude it.
The outline is composited before the gizmos. Apply appearance changes at the
pre-acquisition update boundary and request a scene frame in on-demand mode.

### Solar light gizmo

`GizmoType::SunLight` represents `base::Light::TypeSun`, loading
`assets/sun-light-gizmo.bg2`. A sphere, ring and radial rays identify the emitter;
a long arrow points along local +Z, the direction of emitted light. The sky sun
lies in the opposite direction. A solar light takes priority over an Environment
on the same node; the existing Camera priority is unchanged. Scale, opacity and
visibility are independently configurable alongside other light gizmos.

The asset can be regenerated with `python3 scripts/create_sun_light_gizmo.py`.
It uses named `SolarBody` and `SolarEmissionDirection` submeshes, without transform
handle names or external textures. See [Environment](../draw/Environment.md#solar-gizmo-asset)
for the asset format and [Light](../base/Light.md#solar-lights) for solar units.

`GizmoType::EnvironmentCapture` displays `environment-capture-gizmo.bg2` at a capture node. [EnvironmentCaptureComponent](../scene/EnvironmentCaptureComponent.md)
