# Simulate a scene in Composer

Use a disposable document. Simulation plays a temporary copy. **Stop Simulation** returns to the authored scene, including the editor camera, selection and undo history.

Simulation uses the current document even when Player has a different
[startup scene](../../api/scene/Scene.md#startup-scenes). Composer builds
an independent tree with the same node UUIDs. A component should resolve
targets from its own scene root when playback starts. Holding an editor
node pointer in a cloned component could change the authored scene.
If a trigger fires but the wrong object moves, [check imported references](../draw_composer.md#node-ids-and-imported-references).

## Create physics nodes

The last group in **Create Node** contains three physics presets. You can also add their icons to the Scene toolbar when customizing it.

| Menu item | Toolbar label | Result |
| --- | --- | --- |
| **Physics Domain** | **Create Physics Domain** | Creates a domain with an identity local transform and default gravity. |
| **Player** | **Create Player** | Creates a first-person character with a capsule collider and a child camera. See [Walk and jump](#walk-and-jump) for the dimensions and offsets. |
| **Box Collider** | **Create Box Collider** | Places a node in front of the editor camera with a 1 × 1 × 1 m box collider and no visible geometry. Use it as a static obstacle and adjust its transform and collider in the inspector. |

New nodes go under the selected node, or under the scene root when nothing is selected. Select a physics domain before creating a player or a standalone collider so they belong to that domain. Each preset can be undone in one step. Rigid bodies can be placed at any depth beneath their nearest Physics Domain. Prefer translation and rotation on intermediate grouping nodes to avoid shear from inherited scaling.

## Configure physics timing and contact quality

Select a Physics Domain and set **Update frequency** to 30, 60, 120 or
240 Hz. The default is 60 Hz. Each domain advances its own world at
the selected fixed interval. Change the frequency while editing and
start Simulation to apply it. Higher rates increase the cost of
simulation. The scheduler processes up to eight physics steps per
frame, so a 240 Hz domain needs at least 30 frame updates per second
to keep up with elapsed time.

On a dynamic **Rigid Body**, choose **Motion quality → Linear Cast**
to enable continuous collision detection (CCD) for fast objects. The
default **Discrete** mode is suitable for most bodies. See the
[projectile exercise](../../sdk_quickstart_part_3.md#observe-tunneling-with-discrete-collision-detection)
for a comparison of both modes.

Use the **Restitution** slider (0–1) on a Rigid Body or standalone
static Collider to control how elastic its impacts are. A body with
several collider pieces uses the Rigid Body's restitution for the
whole body.

## Build a drop test

1. Choose **File > New Scene**. Keep the editor camera. Choose **Create Node > Physics Domain** and name it Room. Leave its transform at identity and gravity at (0, −9.8, 0).
2. Create a [Volume](volume.md#output) with **Create Node > Volume**. Use the seed cube to make a floor 10 × 1 × 10 m. Use **Center All**, choose **Drawable + Collider** and **Triangle mesh (static)**, then **Apply**. In the Scene tree drag the floor under Room if necessary. Set its local Y to −0.5 m so its top is at zero.
3. Make another Volume with a centered unit cube, **Drawable + Collider** and **Convex hull**. Apply, place it directly under Room at (0, 3, 0) and add **Rigid Body** in **Dynamic** mode. Frame both objects in the viewport. A triangle mesh on the moving cube would prevent simulation.
4. Open **Window > Settings > User Interface**. Under **Collider Outlines**, compare 1 and 8 pixels at different zoom levels. The outlines follow the objects even when deselected. Restore your [preferences](../../api/ui/Settings_Windows.md#collider-outlines).
5. Choose **File > Save As...** and save in a new location. Select the cube, change its height and undo once. Note its selection, the saved status and the available redo.
6. Choose **Window > Workspace > Simulation**. Expect the handles and outlines to disappear and the cube to settle with its center near Y = 0.5 m. Press **Escape** or choose **Simulation > Stop Simulation**. Expect the cube at Y = 3 m, the original view and selection, and the same saved status. Redo the height change and undo again.
7. Choose **File > Open...** and select the **scene folder**. For `Room/Room.json` select `Room`. Keep its model files beside the JSON in their original layout. Verify the two outputs, component values and original height. Reopening starts fresh history.

To test a rejected start, scale Room to 2. Simulation should report a frame error and leave the document available for correction. Undo the scale change.

## Opening an existing scene

Composer uses the saved camera and player references. If the camera reference is broken, the loader warns and uses the first enabled camera. If none exists, use Import to add the prefab to an existing scene. An invalid player reference produces a warning and leaves the initial player unset. With duplicate IDs the first node keeps the file reference. Review the inspector selections and save to write unique IDs. See the [recovery rules](../../api/db/DrawableSceneFormat.md#node-ids-and-scene-selections).

## Walk and jump

Select Room, choose **Create Node > Player** and rename the new node Visitor. Composer creates the entire branch in one undo step. The root starts at (0, 0.05, 3) with unit scale and no rotation. **Character Controller** resolves motion and ground support. **First Person Controller** reads walking and look settings. The capsule collider has a radius of 0.3 m, a total height of 1.8 m and an offset of (0, 0.9, 0), placing the root at the feet.

The Camera child uses a perspective projection, identity rotation and local position (0, 1.6, 0). Keep the capsule on Visitor so looking up or down only tilts the camera.

In the Scene inspector, select a camera node and choose **Set as main camera** to change the saved editor view. Select a controller node and use **Set as main player** or **Start without a player** to choose the initial input target. These commands participate in undo and redo. An active player override during preview lasts only for that session.

Use separate nodes for different players. Multiple player controllers on the same node cause an inspector warning. The first controller in component order wins and behavior can be unpredictable. A Character Controller and a First Person Controller on the same node are a valid pair.

To use the scene camera for this player, remove the Camera child. Enter Simulation again. Use **Active player** to switch between enabled players or select **No player** for the configured scene camera.

| Input | Expected result |
| --- | --- |
| Start or activate the FPS | The active FPS requests relative mouse input. |
| Left-click in the viewport | Restore capture only if Composer temporarily released it. |
| Mouse | Turn the root and pitch the eye camera within its limit. |
| W, A, S, D | Walk forward (initially −Z), left, back and right. Diagonals keep the same speed. |
| Space | Jump from walkable support. Release and press again for another jump after landing. The inspector also offers E and J. |
| Option+Escape (macOS), Alt+Escape (other platforms) | **Simulation > Release Cursor** keeps playback and the current player active. |
| Right-click | Release the FPS cursor while simulation continues. |
| Escape | Leave an active interaction station. Outside interaction, stop and return to Scene. |

Back in Scene, change **Walk speed**, undo and redo, then repeat playback with an unsaved change. Stop should preserve that edit and its dirty status. See [character setup](../../api/scene/CharacterControllerComponent.md) and [eye camera requirements](../../api/scene/FirstPersonControllerComponent.md).

The [input routing](../../../apps/bg2e_composer/src/AppDelegate.cpp) sends viewport events to the scene graph. The [simulation delegate](../../../lib/src/bg2e/physics/SimulationDelegate.cpp) remembers whether the cursor was captured when Composer temporarily released it. A later explicit request by a component supersedes that decision. Losing focus suspends capture and clears held input. Click the viewport again to resume walking. A scene that starts with a free cursor keeps it free when you click.

## Build an interaction station

Start with the player and floor from [Walk and jump](#walk-and-jump). Use
separate scene nodes for the station and screens. The following example
assumes an unscaled Room with its floor at Y = 0.

1. Under Room, place a node at (0, 1.2, 0) with zero rotation. Add
   [**UI Interaction**](../../api/scene/UIInteractionComponent.md). Keep
   **Size** at (1, 2, 1). Enable [collider outlines](../../api/ui/Settings_Windows.md#collider-outlines)
   to see the box and the rectangle marking its −Z face. The center sets the
   seated eye height. Keep the route into the box clear.
2. Place another node under Room at (0, 1.2, −0.6) with zero rotation. Add
   [**User Interface**](../../api/scene/UserInterfaceComponent.md). The screen
   faces +Z toward the station. Its default 0.4 × 0.3 panel uses 800 × 600
   pixels. Drag **UI Scale** to enlarge the text or double-click to type a value.
   Editing previews the panel and keeps the node selected during resizing.
3. Enter Simulation and walk toward −Z. The camera moves to the center of the
   box in half a second. Click the button below the greeting and check that
   the number increases. Hold **Left Alt** and move the mouse to look around.
   Release the key to keep that view and use the pointer again.
4. Press **Escape**. After the return, walk out of the box and back in to
   reactivate it. To stop simulation instead, press **Escape** again after
   the return finishes.

Add more screens on independent nodes or prefabs. The closest front-facing
panel under the pointer wins. Other scene meshes do not block panel input.
Check **Update distance** if a screen stays frozen. A zero value removes
the distance cutoff. An information display needs only **User Interface**,
though any active station can reach it if it is in range and under the pointer.

To switch on a lamp separately, add a [Trigger](../../api/scene/TriggerComponent.md)
and a [light-switch behavior](../../sdk_quickstart_part_1.md#5-write-a-light-trigger)
to the station node. The two volumes can have different sizes.

## Workshop fixture

With existing macOS Debug binaries, run from the repository root to generate a separate [workshop](../../../tests/physics/ComposerFixture.hpp). The [publication probe](../../../tests/geobuild/volume_publication/main.cpp) writes a folder suitable for Composer.

```sh
fixture="$(mktemp -d)/workshop"
"bin/macos/Debug/geobuild_volume_publication.app/Contents/MacOS/geobuild_volume_publication" --physics-fixture "$fixture"
echo "$fixture"
```

Open the printed folder. Inspect Table's five box pieces and the solid proxy behind the notched Split bench. Enter Simulation and enable **Preview controls**. Choose Elevator under **Body**, press **Raise platform +2 m in 2 s**, capture the viewport and jump during ascent. Expect upward carry and a landing near local foot height 2.2 m. Walk toward the bench. Its solid proxy blocks the recess.

Release capture, choose Table and the Lower deck domain and click **Transfer to selected domain**. The table should retain its world pose at transfer and fall to the lower floor even if it had been asleep. Stop and confirm that Table is back in Workshop. See [transfer rules](../../architecture/physics.md#transfers) and [validation status](../../../plans/physics/progress.md).
