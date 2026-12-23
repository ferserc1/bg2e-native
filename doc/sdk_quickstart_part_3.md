# Application SDK quickstart, part 3 — Share models and prefabs

Build a small display in **Workshop** using two copies of a cone and a
rotating assembly. Then save the scene and follow one model reference all
the way to disk. By the end you should be able to predict which edits affect
one placement, which affect future insertions and which belong to the whole
project. In [section 6](#6-fire-a-library-sphere-on-each-click) you will
use the same catalog to fire a sphere from the camera on each click and
learn how continuous collision detection helps fast projectiles hit thin
obstacles.

Use the Composer and Player built in [part 1](sdk_quickstart_part_1.md).
The ball launcher from [part 2](sdk_quickstart_part_2.md) is optional. A
freshly created SDK project with its default scene also works. This exercise
uses the shared plugin that ships with the template. Sections 1–5 need no new C++. Section 6 adds a component to your project plugin.

## How Composer runs in standalone and SDK modes

The Composer executable you launch sets the application mode at startup.
The mode determines who manages the library catalog and how a saved scene
refers to its models. Switching workspaces or opening a scene leaves the
mode unchanged.

**Standalone mode** is how the general-purpose Composer distributed with
the engine runs. You can work on scenes independently of an application
project. The catalog is a source of assets you can import. For example,
when you insert a cone and save a complete scene, the scene includes the
cone's model files so you can open it without the original catalog.

**SDK mode** is how the editor built from `Workshop/apps/composer/` runs.
The Application SDK supplies the precompiled engine libraries. Workshop
supplies the editor and Player source code, the plugin both load at startup
and the content they share. Composer edits Workshop's catalog, and Player
reads it when it starts. When you insert the same cone, the scene stores
a link to the catalog entry. Player follows that link to load the model.

Use Workshop's build for this exercise. Even if you open Workshop's catalog
in standalone Composer, inserting the cone still creates a local copy. For more detail,
see [Composer's library workflows](apps/draw_composer.md#choose-the-correct-library-workflow)
and [how applications select a mode](api/app/MainLoop.md#application-mode-and-library-lifetime).

## 1. Find the project catalog

Launch **Workshop's Composer** from the project's `bin/` directory as in
[part 1](sdk_quickstart_part_1.md#run). Choose **Window → Workspace → Scene**,
then **Window → Library Panel**. The panel title should point to
`Workshop/content/library/library.json`. To double-check the mode, switch
to **Window → Workspace → Library**. If **File → Open Library** is available,
you launched standalone Composer. Close it and run Workshop's build.
Return to **Scene** to continue.

| Operation | SDK project | Standalone Composer |
|---|---|---|
| Open a catalog | Composer and Player use the project's fixed catalog. | Composer starts with its default catalog under Documents. You can open another catalog and close it to return to the default. |
| Insert a BG2 from the library | Even the first placement is a linked `DrawableInstance`. | A normal library model import creates a `Drawable` owner. |
| Save a complete scene | Shared models stay in the catalog. Private resources travel with the scene. | The scene packages its own models and dependencies for independent use. |

In development, the hosts follow `library-location.txt` to
`content/library/library.json`. The adjacent `content/library/library/`
directory holds the resources. The scene search path only changes where
the hosts look for scenes. A missing or corrupt SDK catalog produces a
diagnostic with its path. It never switches to a personal library.

Open **Unit primitives**. Expect Cube, Sphere, Plane, Cone and Cylinder.
Use **Up** to find **Axis rotation demo** at the root. If you upgraded an
older project, Update preserves your plugin and content. Use a fresh project
for the exercise or follow the [migration guide](../scripts/APPLICATION_SDK.md#shared-library-migration)
and compare the [starter files](../scripts/templates/application/content/library).
Avoid overwriting a working catalog with the sample.

## 2. Give two copies different appearances

1. Open the `lamp` scene from part 1 or a working copy of the starter scene.
   Take note of the files already in its folder. The starter has its own
   local `cube.bg2` and `floor.bg2`.
2. In **Unit primitives**, select **Cone** and choose **Insert Model**.
   Rename it **Left cone** and set its translation to `(-1, 0.5, -3)`.
   Use an unscaled parent with an identity transform for both cones.
3. Insert **Cone** again under the same parent. Name it **Right cone** and
   place it at `(1, 0.5, -3)`. Inspect both nodes. Each has a
   `DrawableInstance`. Neither needs an owner node in this scene.
4. Select the side surface of the left cone and change its albedo to red.
   Leave the right cone untouched. Try Undo and Redo. Only the left cone
   should change. Both placements still share geometry in this document.
5. Save, close and reopen the scene. Verify the colors and positions.
   If a catalog material is available, you can also select a submesh and
   choose **Apply Material**. The resulting settings belong to that placement.
   Editing the catalog modifier later will not reapply it automatically.

## 3. Read the saved link

In `content/scene/lamp/lamp.json` or your chosen scene document, search
for `@library/primitives/cone`. Both placements should contain this pair of
fields. Additional fields describe the placement's appearance.

```json
{
  "type": "DrawableInstance",
  "path": "@library/primitives/cone"
}
```

Follow the path in three steps.

| Where to look | What to find |
|---|---|
| Scene JSON | The prefix `@library/` tells the loader to use the source catalog. |
| [Catalog](../scripts/templates/application/content/library/library.json) | Follow the group ID `primitives` and model ID `cone`. Its `file` is `meshes/cone.bg2`. |
| Resource directory | The physical path is `content/library/library/meshes/cone.bg2`. |

IDs are case-sensitive. The display name, the ID and the filename may all
differ. The engine resolves files by path. For example, the starter scene's
private `cube.bg2` and the library's `meshes/cube.bg2` are separate resources.
Keep published ID paths stable when reorganizing a catalog.

> Tip: In Composer's Library view, you can right-click an asset to open the context menu and select the `Copy Library Path` option to copy its library path to the clipboard. The resource path is copied without the `@library/` prefix. For example, for the cone in the sample library, the copied path will be `primitives/cone`.

Compare the two cones' `submeshes` records. The red surface carries an
override. Omitted material values come from the original on reload. Saving
these placements adds no shared cone BG2 or inherited textures to the scene
folder. A replacement image or a baked map can become a private scene file.

## 4. Insert an animated prefab

1. Return to the root of the Library panel. Select **Axis rotation demo**
   and choose **Insert Model**. Move the root cube above the cones, for
   example to `(0, 2, -4)`.
2. Expand **Cube**. Its direct children are **Sphere** and **Cylinder**.
   Check the Transform, DrawableInstance and **Axis Rotate** on all three.
   The cube uses Y, the sphere X and the cylinder Z. The children inherit
   the motion of the parent as well as running their own animations.
3. Start **Window → Workspace → Simulation**. Stop and change only the
   sphere's amplitude to zero. Play again. Its own travel stops, but the
   parent still carries it around the assembly.
4. Stop, save and reopen the scene. Compare the saved branch with
   [assembly.json](../scripts/templates/application/content/library/library/prefabs/assembly.json).
   Look for `@library/primitives/cube`, `@library/primitives/sphere` and
   `@library/primitives/cylinder`. Each insertion expands the prefab into
   editable nodes with fresh IDs. There is no live `@library/axis-demo`
   link to the hierarchy. Later edits to the prefab affect new insertions.

If the motion component is missing, check that the generated plugin still
calls `application::registerAxisRotate(registrar)`. Close both hosts,
redeploy `deploy_plugins` and reopen the original scene before saving.
[Part 1](sdk_quickstart_part_1.md#7-animate-a-workshop-sign) explains the code.

## 5. Capture a variation for another scene

This optional exercise writes to the project catalog. Save the original
scene first. Rename the edited cube **Quiet display** and switch to
**Window → Workspace → Library**. In the **Scene** tab on the right, expand
the hierarchy and click **Quiet display**. Check the branch path and
descendant count on the left. Click the sphere and expand **Axis Rotate** to inspect its settings,
then select **Quiet display** again.
Both export options require a single selected node.

In the catalog's **Edit** menu, choose **Add From Scene → As Prefab**.
The new entry captures the
branch, including the sphere's edited amplitude. Existing library models
can be reused. When a branch needs new originals the SDK can register them
in a hidden `drawables` group. Use **Show Hidden** to inspect it.

Return to **Scene** and insert **Quiet display** in another working scene.
Check the children and the sphere's amplitude. The original **Axis rotation
demo** should still have its initial settings. Undoing a scene insertion
leaves the published catalog entry intact.

Choose the operation according to what you want to share.

| Library workspace command | Input |
|---|---|
| **Edit → Import BG2** | An existing model file and its dependencies |
| **Edit → Import Prefab** | A supported scene document containing a reusable branch |
| **Edit → Add From Scene → As Model** | A selected drawable owner for a single BG2 export |
| **Edit → Add From Scene → As Prefab** | A selected subtree, including groups and linked instances |

Ordinary external scene imports remain available. Register an asset in the
catalog when you want other scenes to reference it. After duplicating or
importing a branch, check any plugin fields that store node UUIDs, such as
the lamp target from part 1.

### Find the same objects from C++

For a quick check in an existing SDK plugin callback, include
`<bg2e/db/LibraryPrefab.hpp>` and `<bg2e/db/LibraryResolver.hpp>`.
Run this after the host has registered the component factories, on the
application thread with scene updates stopped.

```cpp
bg2e::db::LibraryResolver catalog;
const auto coneFile = catalog.modelFile("primitives/cone");
const auto assemblyFile = catalog.prefabFile("axis-demo");
auto display = bg2e::db::LibraryPrefab::instantiate(catalog, "axis-demo");
```

Inspect the two paths and the detached tree in a debugger. The resolver
takes bare ID paths. The `@library/` prefix belongs in serialized model
fields. This call builds a CPU tree without changing the open scene. Pass
the document's shared drawable cache as the third argument to realize
geometry before insertion. The [runtime example](api/db/Library.md#external-sdk-example)
also shows how to prepare a material and attach the nodes.

## 6. Fire a library sphere on each click

The [ball launcher in part 2](sdk_quickstart_part_2.md) keeps one prepared
ball and reuses it. Here the camera carries a **Muzzle** node. Each left
press requests a fresh sphere from the library. Every projectile has its
own body and countdown, so several can fly at once. You can do this exercise
without completing part 2.

### Copy the resource path

In the **Scene** workspace, open **Window → Library Panel**, enter **Unit
primitives**, right-click **Sphere** and choose **Copy Library Path**.
Alternatively, in **Window → Workspace → Library**, select **Sphere** and
click **Copy** beside **Library path** in the **Identity** section.

Both routes copy `primitives/sphere`. This is the bare, case-sensitive ID
path expected by the component. The serialized model link is
`@library/primitives/sphere` and the physical file is `meshes/sphere.bg2`
inside the resource directory. Only paste the first form into **Library path**.
If copying is unavailable, check the IDs of the entry and its ancestor
groups, resolve any ambiguous full paths and apply your changes.

Copying works in both SDK and standalone Composer. Spawning from a library
requires the SDK host's catalog. In standalone mode `spawnFromLibrary`
logs a warning, returns `false` and leaves the graph untouched.

### Add Click Launcher to the shared plugin

Use an SDK built from an engine revision that includes
`Node::spawnFromLibrary` and `bg2e::physics::MotionQuality`. If your
generated headers predate these, follow
[Update](sdk_quickstart_part_1.md#9-update-an-existing-project) and rebuild
both hosts and the plugin together.

1. Close Composer and Player. Copy the complete
   [ClickLauncher.hpp](tutorials/sdk/ClickLauncher.hpp) from
   `doc/tutorials/sdk/` in the engine checkout to `Workshop/plugin/src/`.
   The header contains the component and its inline registration helper.
2. In `plugin/src/ApplicationPlugin.cpp`, add `#include <ClickLauncher.hpp>`
   with the other includes. Append the following line inside the existing
   `ApplicationPlugin::registerComponents` function. Keep the existing
   Axis Rotate, Light Trigger and any Ball Zones registrations.

```cpp
workshop::registerClickLauncher(registrar);
```

3. Reload the CMake project. Build **deploy_plugins** in the same profile
   as both hosts. For example, from Workshop on macOS with Debug, run
   the following commands. Use `linux-debug` or `windows-debug` on those
   platforms.

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug --target deploy_plugins
```

### Put the muzzle below the camera

Open the simulation scene in Workshop's Composer. In the starter hierarchy,
expand **Physics Domain → Player → Camera**. Use the player's camera, which
moves with the player. The separate **Editor Camera** only frames the edit view.

1. Select **Camera**, choose **Create Node → Group** and name the child
   **Muzzle**. Check that the hierarchy looks like this.

```text
Physics Domain
└── Player
    └── Camera
        └── Muzzle
            Transform
            Click Launcher
```

2. On Muzzle set the **local** translation to `(0, -0.25, -0.8)`, rotation
   to zero and scale to one. The sphere starts 25 cm below the view and
   80 cm forward, clear of the starter player's collider.
3. Choose **Add Component → Click Launcher**. Paste the copied path, select
   **-Z**, set **Lifetime (s)** to `2` and save. Leave the muzzle free of
   drawables and rigid bodies. Each shot supplies its own.
4. Enter **Window → Workspace → Simulation** and click several times in
   the viewport. Turn the camera between clicks. Earlier balls keep flying
   in their original directions under gravity. Holding the button down
   fires once. Each new press launches another ball.
5. Stop, change **Lifetime (s)** to `4` and try **+Y** to shoot upward.
   Restore **-Z** for forward fire. Save and restart Player to verify the
   settings survive a reload.

### Follow a shot through the code

The `clickLauncherType()` helper uses the same [reflection pattern as Axis Rotate](sdk_quickstart_part_1.md#7-animate-a-workshop-sign).

| Inspector field | Saved key | Default | Meaning |
|---|---|---|---|
| Library path | `projectile` | `primitives/sphere` | Model ID path resolved in the current SDK catalog |
| Launch axis | `axis` | `0` (−Z) | One of the six signed local axes of Muzzle |
| Lifetime (s) | `lifetime` | `2` | Positive simulation seconds for each ball |

The ID is an application lookup. It never names a private file. The
component can declare that it has no file dependencies. Resource review
cannot infer this runtime caller, so keep the model registered even if
the review lists it without known callers.

In `mouseButtonDown`, the engine supplies button `0` for the left button.
The simulation guard prevents clicks while editing from firing. The
component uses its own live node to find the nearest Physics Domain. It
converts a point and a direction separately. Translation affects only
the point. The direction is normalized before scaling it to 50 m/s.

```cpp
const auto origin = domain->relativePosition(ownerNode());
const auto velocity = 50.0f * domain->relativeDirection(ownerNode(), localDirection());
```

The **domain** receives the spawn request. Muzzle supplies the initial
pose only. A ball parented to Camera would follow every later camera turn.
The preparation callback captures the position, velocity and lifetime by
value at click time. The following excerpt shows the collider and
rigid body setup. The complete header also validates the model before
preparing it.

```cpp
domain->ownerNode()->spawnFromLibrary(_projectile,
    [origin, velocity, seconds = _lifetime](bg2e::scene::Node& ball)
{
    using namespace bg2e::scene;
    ball.setName("Projectile");
    ball.transform()->setScale(0.2f)->setTranslation(origin);

    auto shape = std::make_shared<ColliderComponent>();
    auto geometry = shape->settings();
    geometry.kind = ColliderComponent::Kind::Sphere;
    geometry.radius = 0.5f;
    shape->setSettings(geometry);
    ball.addComponent(shape);

    auto body = std::make_shared<RigidBodyComponent>();
    auto motion = body->settings();
    motion.mode = RigidBodyComponent::Mode::Dynamic;
    motion.linearVelocity = velocity;
    motion.triggerMask = 0;
    body->setSettings(motion);
    ball.addComponent(body);
    ball.addComponent(std::make_shared<Expiry>(seconds));
});
```

The engine resolves the model against the project catalog and prepares a
linked instance at the same safe update used by `Node::spawn`. The callback
runs on the detached ball before the physics world sees it. The unit
sphere has radius 0.5. Scaling the node by 0.2 scales both geometry and
collider to a radius of 0.1 m. The example assumes a centered, unit-diameter
sphere. If you choose a different shape, adapt the collider as well.
Setting the body's trigger mask to zero keeps projectiles out of the
Workshop trigger zones.

Each ball owns a small runtime-only `Expiry` component. It subtracts
`delta` in `simulationUpdate` and calls `despawn()` once as the counter
crosses zero. The engine removes that ball at a safe update. Only the
launcher and its settings belong to the authored scene.

A `true` return means the request was submitted. To observe a successful
attachment, supply the optional third argument, a callback taking a
borrowed `Node*`. Stopping simulation can invalidate pending shots.
See the [spawn contract](api/scene/Component.md#spawning-from-the-sdk-library)
and [domain coordinate helpers](api/scene/PhysicsDomainComponent.md).

### Observe tunneling with discrete collision detection

The launcher currently leaves `motion.motionQuality` at its default,
`bg2e::physics::MotionQuality::Discrete`. Try firing the 50 m/s sphere
at a thin solid wall before changing the code.

1. Stop Simulation and select **Physics Domain**. Leave its **Update
   frequency** at **60 Hz** for this experiment.
2. With the domain selected, insert **Cube** from **Unit primitives**
   in the Library panel. Name it **Thin wall**, set its scale to
   `(2, 2, 0.05)` and its rotation to zero. Set its translation to
   `(0, 1.4, -2.05)` for the starter player's initial pose. If your
   player starts elsewhere, place the wall a little over two metres
   in front of the camera's starting position.
3. Add a **Collider** to the wall, select **Box** and leave **Full box
   size (m)** at `(1, 1, 1)`. The node scale makes the collider 5 cm
   thick along Z, matching the visible cube. Leave the wall without a
   Rigid Body or Trigger so it acts as a static solid obstacle.
4. Save, enter Simulation, aim at the wall and fire several shots.
   Try from slightly different distances. Some balls may disappear
   behind the wall. Watch for shots that cross the obstacle without
   registering a contact. This is *tunneling*.

Physics advances in fixed steps. With discrete collision detection,
the solver checks for contacts at sampled configurations. A projectile
can be completely in front of a wall at one step and completely behind
it at the next, without ever overlapping the wall at a sampled position.

At 60 Hz, each step lasts approximately 0.0167 s. At 50 m/s our sphere
travels about 0.83 m in that time. The sphere is only 0.2 m in diameter
and the wall is 0.05 m thick. The combined contact interval along a
perpendicular shot is therefore about 0.25 m, much shorter than the
distance the sphere can travel in a single step.

### Enable continuous collision detection

Continuous collision detection (CCD) checks for collisions along the
movement of a body during a physics step. The engine provides two
choices for `physics::MotionQuality`.

| Mode | Collision detection |
|---|---|
| `Discrete` | Tests contacts at discrete steps. This is the default and has the lowest computational cost. |
| `LinearCast` | Sweeps the collider through its linear displacement when the movement exceeds the CCD threshold. This helps detect thin obstacles between samples. |

Close Composer and Player. In your project's `ClickLauncher.hpp`, find
the rigid body setup inside the preparation callback. Add the
`motionQuality` assignment before calling `setSettings`:

```cpp
auto body = std::make_shared<RigidBodyComponent>();
auto motion = body->settings();
motion.mode = RigidBodyComponent::Mode::Dynamic;
motion.motionQuality = bg2e::physics::MotionQuality::LinearCast;
motion.linearVelocity = velocity;
motion.triggerMask = 0;
body->setSettings(motion);
ball.addComponent(body);
```

Keep the launch speed at 50 m/s and rebuild `deploy_plugins` using the
same profile as before. Reopen Composer and repeat the wall experiment
with the same scene, player position and domain frequency. The sphere
should now hit the wall and fall on the near side. CCD detects the
impact during the sweep and allows the solver to resolve the contact.

You can make the same quality choice for an authored dynamic Rigid Body
using **Motion quality → Linear Cast** in the inspector. Use it for fast
bodies that need it because sweeps add computational cost. Linear casts
can still miss collisions caused by rapid rotation of long, thin
objects. See the [body settings reference](api/physics/Bodies.md).

### Compare physics update frequencies

The Physics Domain component also lets you select **30 Hz**, **60 Hz**,
**120 Hz** or **240 Hz**. A higher frequency reduces the distance
traveled in a step and increases the number of physics updates.

| Domain frequency | Distance at 50 m/s |
|---|---:|
| 30 Hz | 1.67 m |
| 60 Hz | 0.83 m |
| 120 Hz | 0.42 m |
| 240 Hz | 0.21 m |

Stop the simulation before changing the domain frequency and start it
again to apply the new value. Each domain has its own rate. For this
projectile, keep **Linear Cast** enabled and restore **60 Hz** after
experimenting. Raising the frequency affects all bodies in the domain
and may reduce tunneling, while CCD targets individual fast bodies.
The [domain settings reference](api/scene/PhysicsDomainComponent.md)
describes the available rates.

## 7. Check Player and distribution

Save and start Workshop's Player with the same simulation scene selected.
If you changed `scene-config.json`, rebuild `stage_scene` first. Confirm
that Player shows the two colors, runs the animation and fires a ball on each left click. In the Library
workspace, **Window → Library Resources** helps identify broken references.
A model with no known scene callers may still be requested by plugin code.

A packaged Player uses the bundled catalog and its resource directory.
The release includes the full library, even entries used only at runtime.
Keep both when transferring the project. Copying a linked scene folder
alone leaves its shared dependencies behind.

Continue with [part 4 — Walk between scenes](sdk_quickstart_part_4.md).
Keep this scene as the destination. You will build a new starting room,
walk through a trigger in Player and reuse the same prefab to come back.

### Technical references

- [Catalog format and paths](libraries/specification.md) defines the JSON contract.
- [Library API](api/db/Library.md) covers typed lookup, snapshots, import transactions and cleanup. Its [C++ example](api/db/Library.md#external-sdk-example) loads resources from a plugin.
- [Drawable scene format](api/db/DrawableSceneFormat.md#drawable-instance) describes submesh overrides and texture inheritance.
- [SDK tooling and distribution](../scripts/APPLICATION_SDK.md) covers maintenance, migration and packaging.
