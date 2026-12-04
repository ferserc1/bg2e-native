# Author geometry in Composer

Choose **Create Node > Create Volume** to start a new builder with a unit cube.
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

## Apply, cancel, save and export

| Action | Result |
| --- | --- |
| **Apply** | Validates and publishes the draft, then returns to Scene. |
| **Cancel** | Discards changes since entry or the last successful save and returns to Scene. |
| **Save / Save As** | Saves the draft with the scene and keeps Volume open. A complete save starts a new Cancel and undo baseline. Cancelling the destination dialog leaves the draft available. |
| **Undo / Redo** | Applies to the current Volume draft while Volume is active. |

Use Scene's **File > Export Selected Model(s)…** on the published wall to
produce an isolated BG2. Keep its packaged texture dependencies beside it.
Import the BG2 into another scene to inspect the local pivot, materials and
UVs. Save a scene when the editable builder recipe needs to travel with the
baked output.

See the [industrial validation fixture](../../../tests/geobuild/interoperability/README.md)
and the [geometry builder architecture](../../architecture/geometry_builder.md).
