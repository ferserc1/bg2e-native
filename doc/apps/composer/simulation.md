# Simulate a scene in Composer

Use a disposable document. Simulation plays a temporary copy. **Stop Simulation** returns to the authored scene, including the editor camera, selection and undo history.

## Build a drop test

1. Choose **File > New Scene**. Keep the editor camera. Choose **Create Node > Group**, name it Room and use **Add Component > Physics Domain** in the inspector. Leave its transform at identity and gravity at (0, −9.8, 0).
2. Create a [Volume](volume.md#output) with **Create Node > Volume**. Use the seed cube to make a floor 10 × 1 × 10 m. Use **Center All**, choose **Drawable + Collider** and **Triangle mesh (static)**, then **Apply**. In the Scene tree drag the floor under Room if necessary. Set its local Y to −0.5 m so its top is at zero.
3. Make another Volume with a centered unit cube, **Drawable + Collider** and **Convex hull**. Apply, place it directly under Room at (0, 3, 0) and add **Rigid Body** in **Dynamic** mode. Frame both objects in the viewport. A triangle mesh on the moving cube would prevent simulation.
4. Open **Window > Settings > User Interface**. Under **Collider Outlines**, compare 1 and 8 pixels at different zoom levels. The outlines follow the objects even when deselected. Restore your [preferences](../../api/ui/Settings_Windows.md#collider-outlines).
5. Choose **File > Save As...** and save in a new location. Select the cube, change its height and undo once. Note its selection, the saved status and the available redo.
6. Choose **Window > Workspace > Simulation**. Expect the handles and outlines to disappear and the cube to settle with its center near Y = 0.5 m. Press **Escape** or choose **Simulation > Stop Simulation**. Expect the cube at Y = 3 m, the original view and selection, and the same saved status. Redo the height change and undo again.
7. Choose **File > Open...** and select the **scene folder**. For `Room/Room.json` select `Room`. Keep its model files beside the JSON in their original layout. Verify the two outputs, component values and original height. Reopening starts fresh history.

To test a rejected start, scale Room to 2. Simulation should report a frame error and leave the document available for correction. Undo the scale change.

## Walk and jump

Under Room create a group called Visitor at (0, 0.05, 3) with unit scale and no rotation. Add both controllers to **Visitor**. **Character Controller** resolves motion and ground support. **First Person Controller** reads walking and look settings. Add a **Collider** to Visitor, choose **Capsule**, radius 0.3 m, total height 1.8 m and offset (0, 0.9, 0). The root is at the feet.

Use **Create Node > Camera** and place the camera directly under Visitor at (0, 1.6, 0) with a perspective projection and identity rotation. Keep the capsule outside the camera branch. Use only one enabled first-person visitor. Enter Simulation again.

| Input | Expected result |
| --- | --- |
| Left-click in the viewport | Capture relative mouse input. |
| Mouse | Turn the root and pitch the eye camera within its limit. |
| W, A, S, D | Walk forward (initially −Z), left, back and right. Diagonals keep the same speed. |
| Space | Jump from walkable support. Release and press again for another jump after landing. The inspector also offers E and J. |
| Right-click | Release capture to operate **Preview controls** while simulation continues. |
| Escape | Stop and return to Scene. |

Back in Scene, change **Walk speed**, undo and redo, then repeat playback with an unsaved change. Stop should preserve that edit and its dirty status. See [character setup](../../api/scene/CharacterControllerComponent.md) and [eye camera requirements](../../api/scene/FirstPersonControllerComponent.md).

The [input routing](../../../apps/bg2e_composer/src/AppDelegate.cpp) uses existing engine events and [relative mouse capture](../../../apps/bg2e_composer/src/SimulationLifecycle.cpp). Losing window focus releases capture and clears held input. Click in the viewport again to resume walking.

## Workshop fixture

With existing macOS Debug binaries, run from the repository root to generate a separate [workshop](../../../tests/physics/ComposerFixture.hpp). The [publication probe](../../../tests/geobuild/volume_publication/main.cpp) writes a folder suitable for Composer.

```sh
fixture="$(mktemp -d)/workshop"
"bin/macos/Debug/geobuild_volume_publication.app/Contents/MacOS/geobuild_volume_publication" --physics-fixture "$fixture"
echo "$fixture"
```

Open the printed folder. Inspect Table's five box pieces and the solid proxy behind the notched Split bench. Enter Simulation and enable **Preview controls**. Choose Elevator under **Body**, press **Raise platform +2 m in 2 s**, capture the viewport and jump during ascent. Expect upward carry and a landing near local foot height 2.2 m. Walk toward the bench. Its solid proxy blocks the recess.

Release capture, choose Table and the Lower deck domain and click **Transfer to selected domain**. The table should retain its world pose at transfer and fall to the lower floor even if it had been asleep. Stop and confirm that Table is back in Workshop. See [transfer rules](../../architecture/physics.md#transfers) and [validation status](../../../plans/physics/progress.md).
