# Geometry builder interoperability probe

Build and link `main.cpp` as a standalone C++20 probe using the normal bg2e
SDK includes and library, and add `apps/bg2e_composer/src` to the include path. Run it with one argument, a new output directory
inside an existing parent. Use the normal offscreen runtime resources. It
prints the actual scene, BG2 and checker texture paths after each check.

- `original/wall.json` is the first native scene save.
- `relocated/wall.json` is a Save As moved together with its baked BG2 and
  texture sidecars. The probe also checks failed Save As and retry.
- `standalone/wall.bg2` is the model-only extraction, with its own texture.
- `empty/empty.json` contains an empty builder and no BG2 model.

The probe tests native scene reloading using baked resources, recipe
retention, group order, and preservation of owner-local positions and both
UV sets. The scene places the wall at (7, 2, 3). The standalone BG2 remains
centered around its local origin and carries separate Brick and Stone
finishes with a checker texture on Brick.

For the TypeScript check, serve this directory, the fixture output, the
installed bg2e-js distribution, and the bg2io WASM artifacts over HTTP from
the same origin. Open `reader.html` with URL-encoded query parameters:

- `sdk` points to the existing `dist/bg2e-js.js`.
- `wasm` points to the directory containing `bg2io.js` and `bg2io.wasm`.
- `scene` points to `relocated/wall.json`.
- `model` points to `standalone/wall.bg2`.

Expect a PASS for both actual files without registering
`GeometryBuilderComponent` in TypeScript. For the visual check, load the
relocated scene and then import the model alone into an empty scene. Verify
the local pivot, both finishes, and unchanged checker placement.


## Industrial validation

Run the same probe from the repository root with
`--industrial NEW_OUTPUT_DIRECTORY assets/simple_cube.obj`. The OBJ and its
MTL provide the imported reference geometry. The destination must be a new
directory inside an existing parent.

- `industrial/industrial.json` contains the two editable coplanar walls,
  the imported reference, an independent material instance, and a camera
  with an orbit controller.
- `standalone/wall.bg2` and the adjacent PNG contain the isolated Split wall
  with its local pivot and regular materials.
- `empty/empty.json` is an empty Composer scene with a camera for importing
  the standalone model.

For the browser probe, use the same query parameters as above and add
`industrial=1`. Set `scene` to `industrial/industrial.json`. Both files must
come from the same run. The probe reads them using the installed TypeScript
SDK and BG2 WASM. It checks geometry, indices, two UV channels, materials,
the loaded checker, and the instance override.

In Composer, select **Split wall** and enter **Geometry Builder > Edit Volume**.
Try repeated clicks through the full-height opening to cycle the wall and
cutter. Test a relative **0.05 m** snap in **Dimensions** and undo. Verify that
the two separate fronts share a pastel material, and that the front around
the ordinary window selects as one region. Hover the cylinder and sphere to
check that UV seams do not split selection. Apply an edit, use **Save As**,
and reopen the copy to compare the preview with the baked geometry.

Customize the Scene and Volume toolbars differently and verify both
layouts after restarting Composer. Check that Delete affects only the
active workspace. Open the empty scene and import `standalone/wall.bg2`
with its adjacent PNG. Check the pivot, checker and finishes against the
wall in the full scene.
