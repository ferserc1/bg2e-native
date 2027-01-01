# Composer

`bg2e_composer`, implemented in [apps/bg2e_composer](../../apps/bg2e_composer/README.md), edits complete scenes through `bg2e::draw`. The standalone draw lightmap generator is not delivered by Composer.

See [editable application components](../api/scene/ComponentEditing.md) for plugin registration, restart requirements, undo depth and specialized project tools.

## Launch and deployment

Run `bg2e_composer [--backend vulkan|metal]`; `--help` lists accepted arguments. Use a backend available on the host. The existing CMake target is `bg2e_composer`; the shared SDL bundle helper deploys engine shaders and assets. Launch with that resource tree, or the macOS bundle and its `Contents/MacOS/bg2e_composer` executable. Native file dialogs require Xcode on macOS; use Ninja on Linux and Visual Studio 17 2022 on Windows. The repository configuration requires `VULKAN_SDK`. See [packaging](../../scripts/PACKAGING.md); source routing alone does not establish native package launch coverage.

Graphics preferences use `draw.bg2e_composer.graphics`, separately from document lighting and former application preference scopes. **Window > Settings > Graphics** exposes active renderer settings; changes persist automatically. JSON import/export is optional. **Window > Settings > User Interface** controls foreground/background scene FPS independently of UI presentation; a zero cap is unlimited.

Use **Window > Settings > User Interface > Skin** to switch between **Dark**
and **Light** in any workspace. The change appears on the next frame and
is saved for the next launch. Composer starts with Dark if the preference is
missing or invalid. **Load defaults** restores Dark.

### Startup document

Composer creates a new document and requests a normal open when
`defaultEditScene` selects a scene in [scene-config.json](../api/scene/Scene.md#startup-scenes).
If the key is empty or absent, the new document stays open. Configuration
or load errors leave it available for editing. Player uses
`defaultSimulationScene` independently. Starting Simulation in Composer
always uses a copy of the open document, including unsaved edits.

### Project scenes in SDK Composer

In the **Scene** workspace of a generated application, choose **Window >
Project Settings**. These project controls are specific to SDK Composer.

1. Under **New scene**, enter an unused **Scene name** such as `World_02`.
   Use ASCII letters, digits and underscores. Windows device names are reserved.
2. Click **Add new scene**. Composer saves `World_02/World_02.json` with
   an orbit camera, sun and environment before asking to switch documents.
   Cancelling the switch leaves the new scene on disk.
3. Use **File > Open Project Scene** to switch between existing scenes.
   The submenu refreshes whenever you open it. In Project Settings, click
   **Refresh** to pick up scenes created elsewhere. Only direct subfolders
   with a matching JSON file appear in the [scene list](../api/scene/Scene.md#project-scenes).
4. To change what opens on the next launch, select both **Editor scene**
   and **Player scene** and click **Apply**. You can choose the same scene
   twice. Creating or opening a scene leaves these choices unchanged.

**Apply** updates `content/scene/scene-config.json` and the current development
configuration, preserving each file's `searchPath`. Build `stage_scene` in
other configurations to refresh them. To clear a startup role, edit the
source JSON manually and build `stage_scene`. If Composer reports mismatched
directories, check the source `searchPath`, rebuild that target and click **Retry**.

During playback, an application component can [request a scene change](../tutorials/bg2e_player/README.md#switch-scenes-in-the-sdk-player)
in SDK or packaged Player. Composer simulation returns `NotSupported`.

### Selection highlight

In the Scene workspace, use **View > Toggle selection highlight** or
**Shift+Space** to cycle through Off → Wireframe 25% → Wireframe 80% →
Wireframe 100% → Outline → Off. Outline draws one contour around the
combined selection, including parts hidden by unselected geometry.

Open **Window > Settings > User Interface** and scroll to **Selection Outline**
to set **Thickness** (1–8 output pixels) and **Color** (RGBA). Changes are
saved for the next launch. **Load defaults** restores a 1 px amber outline.

## Scene, Volume, Library and Simulation workspaces

**Scene** edits the published document and its materials. **Volume** edits
a private builder draft through the same viewport. Start with
**Create Node > Volume** or open **Geometry Builder > Edit Volume** on a
published owner. See the [Volume workflow](composer/volume.md) and
[workspace architecture](../architecture/workspaces.md).

Use **Create Node** to add a physics domain, a first-person player with its own camera, or a box collider. See the [physics presets and toolbar labels](composer/simulation.md#create-physics-nodes).

**Simulation** runs a disposable copy. Use **Window > Workspace > Simulation** to enter and **Escape** to stop. At an [interaction station](composer/simulation.md#build-an-interaction-station), **Escape** first returns control to the player. Press it again after the return to stop. **Simulation > Release Cursor** (Option+Escape on macOS, Alt+Escape elsewhere) temporarily releases an existing capture. Click the viewport to resume it. See the [drop test, first-person controls and workshop fixture](composer/simulation.md). Configure [collider outlines](../api/ui/Settings_Windows.md#collider-outlines) in **Window > Settings > User Interface**. They disappear during playback.

### Choose the correct library workflow

**SDK Composer** opens the application's fixed catalog. Development Player
reads the same `content/library/library.json`. Catalog switching is unavailable.
Insert a BG2 to get a linked instance, or insert a prefab to expand its tree
with independent placements. See [SDK quickstart, part 3](../sdk_quickstart_part_3.md)
for the starter models and animated prefab.

**Standalone Composer** opens `<documents>/bg2e Composer/libraries/default.json` at startup.
It resolves `<documents>` through `PlatformTools::documentsPath()`, which falls
back to the user's home directory if the lookup fails. On first use, Composer
creates an empty catalog with a sibling `default/` resource directory.
If you have a `library.json` catalog from an earlier version, open it from its
original location with **File > Open Library**. Composer does not migrate it
automatically.
Scene and Library share the active catalog, including edits made in Library.
The **Library** panel in Scene and the **Library Catalog** panel in Library
show the active catalog's full path in their title bars.
In standalone Library, **File > Close Library** returns to the default catalog.

In **Scene**, use **Window > Library Panel** to show the catalog below the
viewport. You can insert models and apply material modifiers to selected
submeshes from this panel. These actions appear in the scene's undo and redo
history. The browser keeps its controls in a single fixed row and scrolls the
catalog beneath them. Materials appear in a grid that adapts to the panel width,
with square icon boxes of at least 64 pixels. Catalog icons support PNG and JPEG.
Volume keeps its own tools in the viewport.

In either mode, right-click an entry in the Scene browser and select
**Copy Library Path**. In the Library workspace use **Copy** beside the
saved path under **Identity**. The [Click Launcher tutorial](../sdk_quickstart_part_3.md#6-fire-a-library-sphere-on-each-click)
uses this ID path to launch independent projectiles in an SDK application.

Use **Window > Workspace > Library** to edit a catalog while keeping the current
scene. Standalone users can switch catalogs with **File > Open Library…**.
The catalog sits below the viewport. Library Properties on the left shows
the selected scene branch above the catalog entry properties.

### Choose a branch in Library

1. Open **Scene** in the right-hand **Library Inspector**. Expand branches
   with the arrows and click a node name to select it. A viewport pick also
   reveals the node in the tree. Scene and Library share the selection.
2. Check the branch path, root name and descendant count on the left.
   Hover over a long path to see it in full. Below the tree, inspect the
   node's enabled state, copy its ID and expand its reflected component
   properties and warnings. Switch to the Scene workspace to edit values,
   apply fixes, add or remove components, delete nodes or move branches.
3. Choose **Edit > Add From Scene** in the catalog. This requires exactly
   one scene node. Selecting several nodes or submeshes disables both model
   and prefab export. Click one tree row without Shift to restore export.
4. In both standalone and SDK Composer, choose **As Prefab** to capture the
   whole branch or **As Model** to export a drawable owner. **As Prefab**
   creates a self-contained `.bg2prefab` package in the catalog resource
   directory, including geometry for instances and copies of local assets.
   Selecting nodes in Library leaves
   Scene's undo and redo history intact.

### Edit a material modifier

Selecting a single catalog material opens the **Material** tab beside
**Scene**. Switch between them to inspect the scene without changing the
catalog selection or discarding a material draft. The Material tab disappears
when the catalog selection no longer identifies one material.
Its properties follow the same order and grouping as the Scene material editor. Check a property to include it in the
modifier applied to a scene material. Confirm changes with the corresponding
**Apply** button or with **Save** inside the metadata dialog. Enter metadata
keys and string values as literal text. String values can span multiple lines,
and Composer adds JSON escapes when saving.

**Get Material** uses the first selected scene submesh, including the effective
material of an instance. The Library material editor omits the AO texture and
its UV, scale, and channel settings, which belong to the mesh. This also applies
when capturing a material from Scene.

The catalog's **Edit > Import BG2** accepts multiple files. SDK Composer
also offers **Import Prefab** for external scene documents. Prefabs captured
from the scene can include linked instances without an owner node. Catalog
edits persist separately from the open scene.

Use **Window > Library Resources** to review missing and unused files,
recover BG2 entries, or confirm deletion of selected files. Catalog edits take
effect immediately after confirmation. The Library workspace has no undo or
redo actions. **Window > Workspace > Scene** returns to the preserved scene
history. Keep the catalog JSON and its matching resource directory together
when moving or sharing a library. See the [catalog format](../libraries/specification.md)
and [library API](../api/db/Library.md).

## Toolbar and Window menu

Right-click a toolbar button or an empty area of the toolbar and choose
**Toolbar Settings…** to change the presentation, adjust the icon size, or
choose which actions appear. Drag from **Available Tools** to **Left** or
**Right**. Drop on a row to insert before it, or use **Drop to append** to add
to the end. Move rows between the two sides or drag them back to **Available
Tools** to remove them. Drag **Separator** from the catalog as many times
as needed to create visual groups.

Each workspace saves its appearance and layout across restarts, including
empty sides and separator positions. **Restore Defaults** restores the active
workspace's default appearance and buttons. Scene starts with **Create Cube**,
**Create Plane**, **Create Sphere**, and **Create Volume** on the left, followed
by a separator and **Instance from selected owner**. The right side starts
with **Model Properties**, **Scene**, and **Library Panel**, followed by a separator and
**UV and Lightmap Baker...**. Volume defaults to **Cancel** and **Apply**. Simulation offers **Stop Simulation**.
When the window is too narrow to fit the active layout, **More Tools** exposes
the remaining actions. See [toolbar customization](../api/ui/Toolbar_and_StatusBar.md#toolbar-customization).

Under **Window**, **Settings** contains **User Interface** and **Graphics**.
**Developer** contains **Debug**, **Performance**, and **Import Settings**.
**UV and Lightmap Baker…**, **Scene Resources**, and **Drawable
Instances** remain directly under **Window** after the separator.
**Window** is the last menu in every workspace. Its final entry, **About**,
shows the project logo, engine version, build type, Git commit, and license
information. **Read the license** opens the official GPLv3 text.

## Performance collection and recording

**Window > Developer > Performance** opens live CPU/GPU charts without creating a capture file.
Start Recording selects a JSONL destination; Stop Recording ends that file session.
Closing/reopening the window releases/reacquires only its live collection lease,
so closing the window does not stop an active recording. MainLoop shutdown stops
recording before normal teardown. Graphics Settings has no profiler controls;
Model Edit and the headless tools do not expose this Composer window.

GPU results are polled asynchronously. Vulkan pipeline-boundary intervals and
Metal encoder envelopes have different granularity; overlapping submissions and
nested CPU scopes must not be summed as whole-frame time. See
[profiling ownership and evidence](../architecture/cpu_profiling.md).

## Scene editing

Composer keeps the five most recent recorded commands. A committed property
drag counts as one command. Cancelling the drag restores the previous value.
Project components opt into reversible changes with
[`registerEditableComponent`](../api/scene/ComponentEditing.md#register-a-setting).
Close both hosts before deploying an updated plugin and restart to load it.

Model Properties on the left edits selected drawable submeshes/materials. Scene on the right contains the hierarchy and node inspector. There is no separate Environment Options panel. Select authored camera, light and Environment nodes to edit them. Chain controls edit model joints.

Click the eye on a Scene tree row to hide that branch in the editing viewport.
A dimmed eye indicates a hidden ancestor. Each child keeps its own eye setting.
Hidden nodes remain selected and editable through the tree and inspector.
Viewport clicks pass through them, and their gizmos and selection outlines disappear.
Lights, environments, fonts and ray-traced contributions remain active.
Saving the scene remembers the eye settings. Toggling an eye preserves undo
and redo history. Simulation and lightmap baking ignore these settings.

**Create Node** and **Create Primitive** use the selected parent at the time
you invoke the command, or the document root if nothing is selected. Composer
selects the inserted node and reveals it in the hierarchy. Undo restores the
previous selection and redo selects the new node again. To make siblings,
select their parent again before creating each one.

**Create Node > Procedural Primitive** and the **Create Primitive** toolbar
button create a cube. Choose a shape and edit its dimensions in the Scene
inspector. Releasing a drag or confirming a value commits one geometry edit.
Model Properties edits materials for individual faces. Scenes and prefabs
store [primitive parameters](../api/scene/PrimitiveDrawableComponent.md)
and material references without generating a model file.

Use **Drawable > Convert to Drawable** for mesh edits, UV2 generation,
instances or BG2 export. Undo restores the original parametric component
and its submesh appearance. The individual Cube, Plane, Sphere, Cone,
Cylinder and Torus actions still create conventional drawables.

Most new nodes appear in front of the active camera. **Physics Domain** and
**Player** keep their preset local transforms. **Volume** opens a private
draft in the Volume workspace. Applying a new volume publishes it under the
document root. Drag it under the desired parent afterward.

When typing a scale such as `0.15`, the intermediate `0` stays in the input
field while the preview keeps the last valid transform and orientation.
Complete the decimal to apply it. If an existing parent has a non-invertible
world transform, Composer reports the problem and skips viewport placement.
Correct the parent transform or select another parent and retry.
See [draw queue handling](../api/draw/RendererDeferred.md#invalid-transforms-during-editing).

Choose **Add Component** and start typing to filter the list. Use the arrow
keys and Enter or select a row and click **Add**. The editor allows incompatible
components to be added. Each component detects its own conflicts and displays a
warning and suggested solution in its section. For example, adding **Text** to
a node with **Drawable** keeps both components. Expand **Text** to see the
overlap warning. Move the text to a child node to resolve it.

Shift-click extends selection in the hierarchy, viewport and submesh list. Structural actions use the primary node. Drag reparenting preserves the local transform. A removed Transform is not silently recreated by tools. Scene edits require at least one enabled camera and at most eight enabled authored lights. The scene graph delivers viewport input to enabled components. Orbit controls act only on the current view. Use **Set as main camera**, **Set as main player** or **Start without a player** in the inspector to edit the saved selections. The runtime **Active player** choice lasts for the preview. Framing and viewpoint analysis require supported controller/parent transforms and report unsupported cases. Floor/fill fixtures start disabled and are excluded from authored output.

On fresh Open, the first enabled depth-first Environment is selected. Later additions cannot replace a valid active component. Removing it restores renderer defaults without promoting previously ignored components; a newly eligible component can fill an empty selection. Select the active node to edit procedural RGB, assign floating-point `.hdr`/`.exr`, or Clear its HDR reference. Stored colors survive HDR assignment and become visible after clearing. Browse cancellation preserves the path. Errors remain visible in status/inspector and retain last-good GPU resources. See [Environment selection and generation](../api/draw/Environment.md).

## Exporting an environment

Place a node at the desired capture point and add **Environment Capture** in the inspector. Choose **Equirectangular** or **Cubemap faces**, HDR or SDR, the face resolution and the destination. Use **Export Assets...** to capture the evaluated document, including unsaved appearance edits. The loader shows the current face, conversion and file writing while editing is locked. Cancelling the folder picker leaves the editor idle. Undo can restore a changed directory property. The exported files remain on disk. [Settings and filenames](../api/scene/EnvironmentCaptureComponent.md) · [Operation lifecycle](../architecture/composer_blocking_operations.md)

## Text and font authoring

Select the document root in **Window > Scene**, choose **Add Component**,
select **Text Fonts** and press Enter. Then use **Font declarations > Add bundled Didact Gothic font**
below Components. It declares canonical Didact Gothic as `default` when free;
additional rows use available fontN identifiers. Each row offers identifier,
typed source path, **Choose font file...**, face index, availability, notice
add/remove and font removal. Any scene node may hold a collection; root placement
is recommended, not required. Identifiers resolve scene-wide without shadowing.
Use only trusted project fonts and supply necessary redistribution notices.

The Text creation entry in **Create Node** creates/selects Hello World below the selected node/root.
The **Text paragraph** section exposes multiline UTF-8 content, font identifier/
declared-font list, logical box/font/spacing/margins/wrapping/alignment/overflow
and bitmap resolution. **Text rectangle** exposes world height, aspect/manual
width and pivot. Logical dimensions change layout, bitmap dimensions change
sampling quality, world dimensions change the quad. The readable front is +Z.

**Select text material** selects its one submesh for **Window > Model Properties**.
Use the ordinary material controls for color, Unlit, alpha cutoff and Double
sided; the generated albedo preview remains visible. Its replace/clear source
controls are unavailable, while UV set/scale and sampling remain editable through
regeneration, material paste, history and reopening. Mixed source-changing
selections reject atomically. Gizmos and component-transform editing support Text
and nodes carrying Text Fonts. Picking includes the entire transparent/empty
rectangle and the back when double sided.

Typing/dragging uses the existing queued CPU value transactions and coalesces one
history gesture. Duplicate/delete/reparent, component membership and undo/redo
retain independent text data/materials/generators. The one-drawable-per-node
limitation remains: create child text nodes instead of adding Text to a model
node. Model-only geometry/submesh metadata/UV2 regeneration operations are not
offered for procedural text; use node name/Enabled/transform and text rectangle.

Invalid paragraph values recover with warnings; incomplete declaration drafts
keep the preceding valid row. Same-collection duplicate drafts are no-ops;
duplicates across nodes disable the ambiguous identifier, leaving other text
usable. Missing/unreadable fonts retain editable paths but omit dependent text.
Correct the source or use **Reload fonts / retry text**; unchanged failures are
cached, not retried/logged per frame. This does not catch arbitrary custom
component/native failures or make stb safe for untrusted files.

Save/Save As embeds editable text/material data and packages fonts, notices and
other material images. Text produces neither a BG2 nor generated albedo PNG;
ordinary model nodes still legitimately produce BG2 resources. Required external
copy/serialization failure refuses publication instead of reporting an incomplete
save. Published text resources reopen independently of the source font paths. Linked SDK models still require their catalog. See
[resource IO](../api/db/DrawResourceIO.md#editable-text-and-font-assets),
[API](../api/scene/TextComponent.md) and the separate [programming tutorial](../tutorials/text/README.md).

## Documents and imports

File Open replaces the document; New/Close creates an empty camera-bearing scene. Save/Discard/Cancel protects dirty replacements and quit. Open Scene reads JSON on a worker, validates/deserializes on the main thread, then realizes one component per frame under a visible Loader. Individual image/model uploads and environment generation can still stall a frame. Publication waits for a complete valid candidate; ordinary failures preserve the old document and show an error.

### Portable prefabs

Use the **Scene** workspace to move an editable branch between documents.
A portable prefab needs no camera. For a first import, choose the
[Triangles folder](../api/db/fixtures/Triangles) in the source checkout.

| Task | Command | Choose |
| --- | --- | --- |
| Insert a portable branch | **File > Import Portable Prefab…** | The folder containing the matching `Name.bg2prefab` |
| Package a branch | **File > Export Prefab…** | A name and location for the package |
| Import a model or older scene subtree | **File > Import Model or Prefab…** | A BG2, VWGLB, OBJ, glTF, GLB or legacy scene file |
| Work with catalog assets | [Library workspace](#choose-the-correct-library-workflow) | An SDK catalog entry |

**Import.** Select the intended parent or clear the selection to use the scene
root. Choose the folder itself, for example `Chair/`, containing
`Chair/Chair.bg2prefab`. The branch keeps its local transforms. Import
preserves the scene path, main camera and player, and adds one undoable edit.
Undo removes the entire branch. Redo restores it with its resource identities.
Importing again creates an independent copy. Instances within each copy
still share the geometry identified in that package.

**Export.** Select exactly one node in the hierarchy. Its descendants are
included, even if an instance uses geometry owned outside the selection.
Enter `Chair` or `Chair.bg2prefab` under the desired parent directory.
Both create `Chair/Chair.bg2prefab`. Move the entire folder, including
images and fonts. Export leaves the scene path, selection, undo history
and unsaved changes intact.

**Replacement.** Check the folder shown in the confirmation. Replacing it
deletes every old file that the new package does not use. If the native
dialog already confirmed the exact document and the folder contains only
that document, Composer skips a second prompt. A different final path or
additional entries require folder confirmation. A nonempty directory
without a valid matching prefab document is rejected. Cancel to leave
the existing package intact.

**Progress and warnings.** Press **Esc** while the loader is active to
cancel before insertion or publication. A running resource operation may
finish first. Check the status bar after loading. Composer keeps the
children of unfamiliar nodes and skips components that cannot be loaded
or retained for undo. Warnings identify the affected records. Re-exporting that
tree omits the skipped components. To keep them, enable the relevant
plugins and import the original package again. If Composer cannot determine
a component’s file dependencies, export fails and preserves the old package.

**Keep both scene and prefab directories under engine control.** Do not
edit their contents manually. Prefab replacement automatically removes
unused files. Scenes use the manual **Window > Scene Resources**
workflow. Keep the source prefab available while editing. To make the
scene independent, perform a complete scene save and reopen the saved
scene before moving the source package.

See the [portable format](../api/db/PortablePrefabFormat.md) for the
geometry index, material inheritance and supported dependency fields.

### Model and legacy scene imports

These imports insert below the selected node or scene root and retain the
scene save path. The file picker accepts BG2/VWGLB, OBJ/MTL, static glTF/GLB
and scene JSON prefabs. CPU parsing is asynchronous. Main-thread realization
is synchronous. The local queue allows 16 waiting jobs. Cancellation and
document replacement reject stale publication. A third-party parser or an
active realization call can finish first. Keep external files available
until realization finishes.

### Node IDs and imported references

Select a node in the Scene hierarchy to see its read-only **Node ID**.
**Copy ID** copies the full UUID. Renaming or reparenting a node preserves it.

| Operation | Node identity |
|---|---|
| New node | Receives a fresh UUID |
| Open and save | Preserves saved IDs and writes generated IDs for missing, empty or repeated entries |
| Simulate | Preserves IDs in an independent tree. Stopping discards the copy |
| Import a portable prefab | Assigns new UUIDs and remaps internal `nodeId`, `sourceNodeId`, `targetNodeId` and `nodeIds` fields |
| Import a legacy scene or duplicate a branch | Assigns new UUIDs throughout the inserted subtree |

**Check custom references after import.** Portable prefabs remap the named top-level fields above. Composer cannot tell
which string properties contain node UUIDs. A copied value can fail to resolve
or still refer to the original object if it remains in the same scene.

For example, after importing a room with a light trigger and a lamp, select
the **imported lamp**, click **Copy ID**, then select the trigger and paste
the value into its editable `target` field. Repeat for other internal links,
including elevator platforms. Save, reopen and simulate. Verify that only
the intended copy reacts. Keep references to external nodes if they are
intentional. The same check applies after duplicating a branch.

### Import settings

**Window > Developer > Import Settings** controls local units/Z-up conversion and the localhost HTTP service, enabled by default on port 8643 with preference scope `draw.bg2e_composer.import`. Another Composer using that port causes a visible bind failure. See the [HTTP protocol](composer/import_service.md) and [draw import lifecycle](composer/draw_import_lifecycle.md).

Unregistered/untyped or malformed component entries warn and are skipped; subsequent valid graph data continues loading. Registered parser/constructor failures remain errors. Incremental Open isolates
recoverable drawable resource failures, retains their references and reports an
aggregate warning; unrelated component errors retain their existing contracts. Typed save omits skipped representations; [raw JSON IO](../api/db/SceneReferences.md) preserves them.

File > Open selects the containing `Name` folder. Save/Save As uses the `Name/Name.json` layout and [complete resource IO](../api/db/DrawResourceIO.md), copying private image sources once per canonical path and exporting assigned GPU-only 2D images as PNG/HDR mip zero. Runtime placeholders are not saved; authored mip chains are not exported. Keep the document and resources together. Reference-only save does not export pixels. Export Selected Model(s) writes directly selected models and joints without descendants or node placement; each item commits separately, so earlier exports survive a later failure.

## Integrated scene baking

The UV/Lightmap window targets its preview drawable, selected hierarchy subtrees or all document drawables. Generate UV2 where needed. Genuine overlaps warn without excluding targets. One live baker and one submitted frame run at a time against frozen sources; all targets complete before material preparation/adoption. The baker freezes evaluated appearance, transforms, lights and environment at start.
Registered model owners are captured as instances sharing retained raster/BLAS;
instance appearances are independent. Ordinary appearance/navigation edits can
continue against that snapshot, while shared geometry replacement invalidates
source checks. Submitted old resources remain retained until GPU retirement. Document changes produce a persistent warning that results may no longer match the edited scene. Existing unsaved changes do not prevent baking. Explicit Cancel, starting a replacement bake, successful New/Open and application shutdown stop the job; actual GPU/capability failures remain errors. Required RT capability failures leave ordinary editing usable; no-RT rendering does not promise RT baking.

Defaults are Ray traced GI, resolution 512, 16 accumulation iterations, 8 samples per pixel and 3 GI bounces. The iteration control is limited to 1–30. AO shows radius; GI shows bounces and maximum distance, with exposure visible only for RGB8. Hidden controls retain their values.

All targets finish before automatic application. A changed document revision alone does not reject results. Removed/replaced destination components or changed geometry prevent automatic
application; shared source changes may invalidate accumulation itself. Successful
document replacement retires old jobs and queued application eligibility.
Independent material/image snapshots consume memory, while registered model
raster/BLAS versions are retained per resource.

Select a completed target for its own map preview. Applied maps use linear RGB UV2 with explicit baked AO/GI metadata. RGB8 uses temporary PNG sources; float output uses standard Radiance HDR with RGBE quantization. The default is RGB8 PNG; GI exposure applies to RGB8 only. Applied images and temporary sources remain available for complete Save. Interactive adoption rejects values outside finite half-float range. Material adoption prepares all targets first and uses the existing retained
EditMaterials batch command for appearance and undo/redo. Preparation failure
leaves receivers unchanged; history execution/replay retains its existing fault
handling. This is separate from the [standalone batch](../api/bake/StandaloneBakeBatch.md)'s
protected whole-generation disk publication. Instance maps remain independent and
serialize with each instance's materials. Generate UV2 on their shared owner.

Tracing tables use exact device budgets up to 16384, including sampler limits. Excess image/sampler pairs warn and use neutral texture fallback while keeping geometry and raster materials. Direct query shadows also retain the scene on overflow. Essential procedural text masks are an exception to neutral/rectangular visibility fallback: if their alpha descriptor cannot be represented, traced text/shadow contribution is omitted rather than becoming a rectangular blocker. Materials remain independently owned. See [tracing resources](../api/draw/TracingSceneResources.md) and [query shadows](../api/draw/RendererDeferred.md).

## Implementation and validation

[DocumentIo.cpp](../../apps/bg2e_composer/src/DocumentIo.cpp), [SceneEditor.cpp](../../apps/bg2e_composer/src/workspaces/scene/SceneEditor.cpp), [ImportActions.cpp](../../apps/bg2e_composer/src/ImportActions.cpp) and [EditorBaking.cpp](../../apps/bg2e_composer/src/EditorBaking.cpp) own application policy. Shared graph/root/clone hooks are described in [scene API](../api/scene/index.md). No engine API depends on Composer's import queues.

The [guided workflow](../tutorials/draw/composer.md) and manual [IO](../../tests/draw/composer_io/README.md), [import](../../tests/draw/composer_import/README.md) and [baking](../../tests/draw/composer_baking/README.md) matrices guide lead validation. M07 implementation/corrections are accepted by continuation; exact backend, HTTP and package coverage is unspecified. Documentation checks are static, with no new runtime run implied.

## Drawable instances

For the schema and asset references written by Composer, see the
[drawable scene format](../api/db/DrawableSceneFormat.md).

Open **Window > Drawable Instances** to inspect document cache entries, source and
export paths, revision, logical users and the selected component's submeshes.
Load a BG2/VWGLB into the resident cache independently of inserting nodes. Loading
and unloading are outside undo history and do not mark the document dirty. Unload
requires no owner, instance, history, job or frame use; browser display alone does
not retain a use.

**Create instance** from a cache entry uses its original material/submesh defaults.
**Create instance from owner** uses the selected owner's current in-memory
materials, textures/lightmaps, model submesh placement, names, groups,
visibility and tracing eligibility. No preliminary save is required. The new
appearance is independent, while geometry and BLAS retain the shared identity.
Undo/redo restores the captured instance rather than resampling the owner.

Select instance submeshes for the ordinary material/property editor. Edit color,
textures/sampling, baked indirect maps, metadata and visibility. Use the node
transform gizmo to place the instance in the hierarchy.
Geometry and UV2 actions require owners; mixed owner/instance geometry actions
reject. **Replace owner geometry...** propagates geometry through the stable
identity, reconciles properties by index and retains before/after state for undo.
Rebind/removal and node duplicate/delete remain ordinary undoable scene commands.

The Drawable Instance type gizmo is hidden by default. Enable its small pair of
offset wireframe cubes under **Window > Settings > User Interface > Gizmos > Drawable Instance**.
Visibility/scale/opacity there affect the helper, not saved model appearance.

Complete Save exports each used shared model once and serializes per-instance
appearance/images in the scene. Unused cache entries are not persisted. New/Open
starts a fresh document cache and retires old document bake jobs. An internal
Scene Resources cleanup reload instead preserves reviewed cache contexts and
cache-only entries. Loading a cache entry after analysis invalidates cleanup
review. Protected runtime roots include independent maps and required retained
sources; true reopening drops unused, nonpersisted protection.

Recoverable missing-model/material loads retain references and show aggregated
warnings while other resources continue opening. Pending independent model copies
are reported until complete saving succeeds. A recoverable partial save keeps
Composer dirty; the previous complete files remain where possible. Cleanup reload
with unresolved resources aborts before deletion. See
[cache architecture](../architecture/drawable_caches_and_instances.md),
[instance API](../api/scene/DrawableInstanceComponent.md) and
[cleanup policy](../api/db/SceneResourceManager.md).
