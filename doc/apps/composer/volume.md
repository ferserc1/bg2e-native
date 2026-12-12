# Author geometry in Composer

Choose **Create Node > Volume** to start a new builder with a unit cube.
To modify an existing builder, select its owner and choose **Geometry Builder
> Edit Volume** in the inspector. Volume shares the scene viewport and camera.
Changes are drafted until published.

## Geometry and dimensions

In **Geometric Editing**, add cubes, cylinders or spheres. The first operand
seeds the solid. Arrange later operands in evaluation order and choose
Union, Subtract or Intersect. Repeated clicks at the same viewport position
cycle through overlapping operand hits, including cutters. Dragging an
unclaimed viewport gesture navigates the camera.

Choose **Translate**, **Rotate** or **Dimensions**. Dimension handles are
cubes at signed face or bounding-box centers. Drag along a selected
handle's axis to change the extent while holding the opposite side fixed.
Use the numeric dimension controls for an exact size. Escape cancels an
active viewport gesture first.

Scene and Volume share **Linear snapping**, **Linear step** and **Grid
alignment**. The default step is 0.05 scene units with snapping initially
off. **Relative** quantizes displacement from the start of a drag.
**Absolute (world axes)** uses the world grid for eligible axes.

## Apply materials to surfaces

Open **Surface Materials** when the current preview contains geometry.
Click to select a surface or Shift-click to add or remove surfaces.
Yellow outlines mark selected surfaces and white outlines mark hover.
The fill shows the material's preview color.

- Choose **Material for selected surfaces** to apply an existing slot.
- Enter a unique **New material name** and choose **Create and apply
  material** to create and assign a slot together.
- Choose **Default material** to clear a custom assignment. Reassignment
  moves each selected surface out of its previous slot. Unused slots are
  removed as part of the same edit.

Disconnected fronts can share a finish. An ordinary window leaves a
connected surrounding front, and a curved surface stays selectable across
UV seams. Pastel colors are viewport aids. Edit the published drawable's
material attributes in Scene.

## Output

Use **Center All** to translate every operand together so the evaluated local bounding box is centered at the node origin. This includes the effect of boolean cuts. The node transform stays fixed. Undo reverses the centering as one draft edit. An empty result has no center.

| Output | Use |
| --- | --- |
| **Drawable** | Visible geometry. Add a manual primitive collider in Scene for a simple proxy. |
| **Collider** | Invisible collision surface. Select the node in the tree and check its outline. |
| **Drawable + Collider** | Visible geometry and collision from the same evaluated result. |

For a collision output choose **Triangle mesh (static)** to retain recesses on fixed scenery or **Convex hull** for a moving body. The hull fills recesses. For detailed visuals and a simpler proxy use separate sibling volumes under one body. Keep the moving proxy convex.

Change generated collider membership here. A manual collider already on the node blocks generating a second one. A destination change that removes a drawable can be blocked by instances or active resource users. Apply commits a changed draft as one Scene edit. See [publication](../../api/scene/GeometryBuilderComponent.md) and the [drop test](simulation.md#build-a-drop-test).

## Apply, cancel, save and export

| Action | Result |
| --- | --- |
| **Apply** | Validates and publishes the draft, then returns to Scene. |
| **Cancel** | Discards changes since entry or the last successful save and returns to Scene. |
| **Save / Save As** | Saves the draft with the scene and keeps Volume open. A complete save starts a new Cancel and undo baseline. Cancelling the destination dialog leaves the draft available. |
| **Undo / Redo** | Applies to the current Volume draft while Volume is active. |

Use Scene's **File > Export Selection...** on the published wall to
produce an isolated BG2. Keep its packaged texture dependencies beside it.
Import the BG2 into another scene to inspect the local pivot, materials and
UVs. Save a scene when the editable builder recipe needs to travel with the
baked output.

See the [industrial validation fixture](../../../tests/geobuild/interoperability/README.md)
and the [geometry builder architecture](../../architecture/geometry_builder.md).
