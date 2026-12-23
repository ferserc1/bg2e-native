# Application SDK quickstart, part 4 — Walk between scenes

Build a green floor tile that takes you from a new scene called `loader` to
the `lamp` scene from [part 3](sdk_quickstart_part_3.md). Then turn the tile
into a prefab, put a copy in `lamp` and use it to walk back.

| Where you start | Sign above the tile | Where you arrive |
|---|---|---|
| `loader` | `lamp` | The workshop with the lamp |
| `lamp` | `loader` | The new room with the green tile |

Use the **Workshop** project from the preceding exercises. If you did part 3
in `default`, use `default` everywhere this guide says `lamp`, including the
sign and the component setting. The destination needs a working first-person
player and a floor. Save that scene before continuing.

If you can already see **Window → Project Settings** and the **Scene** tab
in the Library workspace, you have the editor features used below. For an
older project, [update the SDK and hosts](sdk_quickstart_part_1.md#9-update-an-existing-project)
and rebuild **bg2e_composer**, **bg2e_player** and the application plugin
together before starting.

> **Test the transition in Workshop's Player.** Composer's Simulation runs
> a temporary copy of the open document. It cannot replace that document
> with another project scene. Even in SDK Composer, the scene request
> returns `NotSupported`. You can inspect the layout there, but walking onto
> the tile in Simulation will never take you to the next level.

## 1. Create `loader` and choose the startup scenes

Launch **Workshop's Composer** from your project's `bin/` directory. Go to
**Window → Workspace → Scene**. Two menus in this workspace serve different
purposes.

| Menu | What it changes |
|---|---|
| **Window → Project Settings** | Creates scenes on disk and lets you choose which scene each host opens on its next launch. |
| **File → Open Project Scene** | Opens an existing scene in the editor now. Both startup choices stay unchanged. |

### Why these menus belong to the SDK

The generated Composer starts in `ApplicationMode::SdkComposer`. It knows
which application owns the content, where development builds run, and which
scene directory Composer and Player share. This lets **Project Settings**
update both the project's source configuration and the configuration used
by the running build. It also gives **Open Project Scene** a precise set of
folders to list.

Standalone Composer edits documents from unrelated directories. An open
document gives it a folder, but no associated application project or Player
configuration to update. There is also no project directory from which to
enumerate sibling levels. Both menus are absent by design. **File → Open**
still opens individual scene folders. Opening a Workshop document in that
editor does not change its application mode.

### Set up the first launch

1. Open **File → Open Project Scene** and check that `lamp` appears.
   Remember the exact spelling. The menu is rebuilt each time it opens.
2. Open **Window → Project Settings**. Under **New scene**, enter `loader`
   in **Scene name** and click **Add new scene**. Accept the switch to the
   new document. Composer has already saved an orbit camera, sun and
   environment. If you cancel the switch, open **File → Open Project Scene
   → loader** instead of creating it again.
3. In **Project Settings**, choose `loader` for **Editor scene** and
   **Player scene**. Both fields need a valid selection before **Apply**
   becomes available. Click **Apply** and look for **Startup scenes saved.**
   Use **Refresh** if a scene created elsewhere is missing from this window.
4. Close Project Settings. Check that the open document is `loader`.
   Changing the startup choices alone does not switch the open document.

In a standard Workshop project, the scene files now include

```text
content/scene/
├── scene-config.json
├── lamp/
│   └── lamp.json
└── loader/
    └── loader.json
```

The two relevant fields in `content/scene/scene-config.json` should read

```json
{
  "defaultEditScene": "loader",
  "defaultSimulationScene": "loader"
}
```

**Editor scene** controls Composer's next launch. **Player scene** controls
Player's next launch. Later you can keep Player starting in `loader` while
you edit `lamp`. An optional `searchPath` places the scene folders below
another directory. Keep that field if present. **Apply** preserves the paths
used by the source file and the current build. After a manual JSON edit,
or to refresh another build configuration, build the `stage_scene` target
in that configuration.

A project scene name is the folder name. The quick menu and the runtime
API look for a direct child folder containing a regular JSON file with
the same stem. For `lamp/lamp.json`, enter just `lamp`. Neither the name
of a node inside that document nor a path such as `lamp/lamp.json`
identifies a project scene to the switching API.

## 2. Give the player a floor

Keep **Camera** and **Env and Light**. The orbit camera is useful for
editing. The Player preset adds its own eye camera for walking.

All coordinates below are local to the parent, in metres, in **X, Y, Z**
order. Y points up. Select the intended parent before every creation.
Composer selects the new child automatically, so creating the next object
immediately would put it one level too deep.

1. Select the top-level **Scene** node. Choose **Create Node → Physics
   Domain**. Leave its translation and rotation at zero, scale at `(1, 1, 1)`
   and gravity at `(0, -9.8, 0)`. The domain owns the physics world in which
   the floor, player and trigger will interact.
2. Select **Physics Domain**, choose **Create Node → Cube** and rename the
   new node `Floor`. Under **Transform**, set translation to `(0, -0.25, 0)`,
   rotation to zero and scale to `(20, 0.5, 20)`.
3. On **Floor**, click **Add Component**, search for **Collider** and add it.
   Choose **Shape → Box**. Leave **Full box size (m)** at `(1, 1, 1)` and
   **Local offset (m)** at zero. Leave **Rigid Body** off this node.
4. Select **Physics Domain** again and choose **Create Node → Player**.
   Keep the preset's translation `(0, 0.05, 3)`, zero rotation and unit
   scale. Verify that **Character Controller**, **First Person Controller**
   and the capsule **Collider** are on **Player** and **Camera** is its child.
   Choose **Set as main player** if the inspector offers it.
5. Choose **File → Save**. This gives you a working starting point before
   adding the plugin code. Close Composer and Player.

**Why a unit collider?** The cube starts one metre wide on each axis. The
box collider multiplies its full size by the node's scale, so both the
visible box and the static collision shape now measure **20 × 0.5 × 20 m**.
Entering those dimensions again in the collider would scale it twice.
The floor extends 0.25 m above its centre, putting its top at Y = 0.
The player's origin is at its feet, just above the surface.

## 3. Write `SwitchLevelComponent`

The tile has two jobs. The engine's **Trigger** detects an overlap.
Our component decides whether the visitor can use the tile and where to
send it. Both components will live on the same node. The visible cube
and the sign will be siblings, so changing their size cannot resize the
sensor.

Create the following two files under `Workshop/plugin/src/`. Everything
needed for the new component is included here. The project already collects
C++ files in this directory.

### The header — `SwitchLevelComponent.hpp`

The only authored value is a string called `sceneName`. Composer needs a
getter to display it and a setter to apply edits and undo them. The setter
only stores text. If it tried to open a level, typing the first letter or
restoring an edit could start a transition.

```cpp
#pragma once

#include <bg2e/plugin/ComponentRegistrar.hpp>
#include <bg2e/scene/Component.hpp>

#include <filesystem>
#include <memory>
#include <string>

namespace workshop {

class SwitchLevelComponent final : public bg2e::scene::Component {
  public:
    BG2E_COMPONENT_TYPE_NAME("workshop.SwitchLevelComponent")

    std::string sceneName() const;
    void setSceneName(std::string value);

    std::shared_ptr<bg2e::scene::Component> clone() const override;
    std::shared_ptr<bg2e::json::JsonNode> serialize(const std::filesystem::path& basePath) override;
    std::shared_ptr<bg2e::json::JsonNode> serializeReferences(const std::filesystem::path& basePath) override;
    void deserialize(std::shared_ptr<bg2e::json::JsonNode> data,
        const std::filesystem::path& basePath) override;

    void onTriggerEnter(std::weak_ptr<bg2e::scene::Node> self,
        std::weak_ptr<bg2e::scene::Node> other) override;

  private:
    std::string _sceneName;
};

void registerSwitchLevel(bg2e::plugin::ComponentRegistrar& registrar);

}
```

There are three names to keep straight. `SwitchLevelComponent` is the C++
class. `workshop.SwitchLevelComponent` is the persistent type written into
scenes and prefabs. Keep it stable so a saved component can be reconstructed.
**Switch Level** will be the label people search for in Composer.

### The implementation — `SwitchLevelComponent.cpp`

Put the next **four C++ blocks in order in the same file**. The first opens
the `workshop` namespace and the fourth closes it.

#### A. Store the destination

```cpp
#include <SwitchLevelComponent.hpp>

#include <bg2e/base/Log.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/reflection/Builder.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/Scene.hpp>

#include <utility>

namespace workshop {

std::string SwitchLevelComponent::sceneName() const
{
    return _sceneName;
}

void SwitchLevelComponent::setSceneName(std::string value)
{
    _sceneName = std::move(value);
}
```

A new component starts with an empty string. That is a valid editing state.
We can attach the component before choosing its destination. The trigger
handler below will report an empty name if a player actually walks onto an
unconfigured tile.

#### B. Preserve the setting through duplication and saving

```cpp
std::shared_ptr<bg2e::scene::Component> SwitchLevelComponent::clone() const
{
    auto copy = std::make_shared<SwitchLevelComponent>();
    copy->setSceneName(_sceneName);
    copy->setPriority(priority());
    copy->setIgnoreSerialization(ignoreSerialization());
    return copy;
}

std::shared_ptr<bg2e::json::JsonNode> SwitchLevelComponent::serialize(
    const std::filesystem::path& basePath)
{
    auto data = Component::serialize(basePath);
    data->objectValue()["sceneName"] = bg2e::json::JSON(_sceneName);
    return data;
}

std::shared_ptr<bg2e::json::JsonNode> SwitchLevelComponent::serializeReferences(
    const std::filesystem::path& basePath)
{
    return serialize(basePath);
}

void SwitchLevelComponent::deserialize(std::shared_ptr<bg2e::json::JsonNode> data,
    const std::filesystem::path&)
{
    deserializeCommon(data);
    bg2e::json::ObjectReader reader(data);
    setSceneName(reader.getString("sceneName").value_or(""));
}
```

- `clone()` creates a detached component. The copy gets its own destination
  and the original's common settings. Changing the copy cannot change the
  original tile.
- `Component::serialize` supplies the type and priority. Adding `sceneName`
  makes the destination survive a save and a restart. A scene name is a
  logical identifier. There is no file to copy or path to rewrite, so a
  reference-only save can use the same representation.
- `deserializeCommon` restores priority. The reader then looks up the same
  key we wrote. A missing or non-string value leaves the tile unconfigured.
  Loading a document never activates the tile.

#### C. Accept first-person visitors and request a scene

```cpp
void SwitchLevelComponent::onTriggerEnter(std::weak_ptr<bg2e::scene::Node>,
    std::weak_ptr<bg2e::scene::Node> other)
{
    const auto visitor = other.lock();
    if (!visitor || !visitor->getComponent<bg2e::scene::FirstPersonControllerComponent>())
    {
        return;
    }

    auto* current = scene();
    if (!current)
    {
        return;
    }

    using Result = bg2e::scene::SceneOpenResult;
    const auto result = current->openProjectScene(_sceneName);
    switch (result)
    {
    case Result::Accepted:
        return;
    case Result::InvalidName:
        bg2e_log_warning << "Switch Level needs a scene folder name: " << _sceneName << bg2e_log_end;
        break;
    case Result::SceneNotFound:
        bg2e_log_warning << "Project scene not found: " << _sceneName << bg2e_log_end;
        break;
    case Result::NotSupported:
        bg2e_log_warning << "Use the SDK Player to switch scenes." << bg2e_log_end;
        break;
    case Result::NotActive:
        bg2e_log_warning << "This scene is not the active simulation." << bg2e_log_end;
        break;
    case Result::Busy:
        bg2e_log_warning << "Another scene change is pending." << bg2e_log_end;
        break;
    }
}
```

The first argument identifies the node receiving the event. We leave it
unnamed in the definition because the component already has access to its
scene. The second argument is the other participant. `lock()` gives us a
temporary strong reference if that node still exists.

The preset places the character collider and **First Person Controller**
on the same node. Checking that node lets the player through even if you
rename it. The balls from part 3 can enter the box without changing levels.
In a scene with several first-person characters, **any** of them passes this
test. It checks the component, not which character currently owns input.

`onTriggerEnter` runs when the overlap begins. Standing on the tile does
not submit another request every frame. `openProjectScene` queues a change
on the active Player. `Accepted` means Player will attempt it after the
current callbacks finish. Return immediately and let Player validate the
document, stop the old simulation and load the next one. Do not retain node
pointers for use in the next scene. If another request is already pending,
the first one wins.

#### D. Tell Composer and Player how to construct the component

```cpp
void registerSwitchLevel(bg2e::plugin::ComponentRegistrar& registrar)
{
    using T = SwitchLevelComponent;
    using Result = bg2e::plugin::ComponentRegistrar::Result;

    bg2e::reflection::TypeInfoBuilder<T> type(T::staticTypeName());
    type.displayName("Switch Level");
    type.property("sceneName", &T::sceneName, &T::setSceneName);

    if (registrar.registerEditableComponent<T>(type.build()) == Result::Registered)
    {
        registrar.declareNoFileDependencies(T::staticTypeName());
    }
}

}
```

`type.property` connects the key `sceneName` to the two accessors from
block A. The getter and setter both use `std::string`, so Composer can
provide a text field. Registration also supplies the factory Player needs
when reading the saved type. Reflection makes a property editable. Block B
makes it persistent. You need both to author a tile and use it after launch.

The dependency declaration tells the scene and prefab resource scanners
that this component contains no file paths. Player resolves the name through
the project's scene directory. Both scene folders must still be present
when you distribute the application.

## 4. Load the component in both hosts

Open the existing `plugin/src/ApplicationPlugin.cpp`. Add this include
beside the other includes, outside the anonymous namespace.

```cpp
#include <SwitchLevelComponent.hpp>
```

Inside the existing `ApplicationPlugin::registerComponents` body, append
this call after the previous registrations.

```cpp
workshop::registerSwitchLevel(registrar);
```

Keep the existing registrations, including **Axis Rotate**, **Light Trigger**
and any launchers. Player still needs them when it opens `lamp`. Defining
the registration helper in the new source file alone would leave it unused.
This call runs it when each host loads the shared application plugin.

With both hosts closed, reload the project's CMake configuration so it picks
up the new `.cpp` file. In CLion, build **deploy_plugins** in the profile
used for both applications. From a terminal in `Workshop/`, the equivalent
Linux Debug commands are

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --target deploy_plugins
```

Substitute `windows-debug` on Windows or `macos-debug` for Xcode on macOS.
Use the same configuration you used to build the hosts.

Launch Workshop's Composer again. It should open `loader` with the saved
floor and player. If **Switch Level** is missing from **Add Component**,
check the registration call and startup log before continuing.

## 5. Build the green tile and its sign

The finished hierarchy should look like this. Brackets describe important
components. Only the branch starting at **LevelGate** will become the prefab.

```text
Scene [Text Fonts]
├── Camera
├── Env and Light
└── Physics Domain
    ├── Floor [Drawable, Collider]
    ├── Player [Character Controller, First Person Controller, Collider]
    │   └── Camera
    └── LevelGate [Transform]
        ├── visual [Drawable]
        ├── trigger [Trigger, Switch Level]
        └── text [Text]
```

### Declare the default font on the scene root

1. Select **Scene**, the top row of the hierarchy. Click **Add Component**,
   search for **Text Fonts** and press Enter. If the component is already
   there, use it.
2. Scroll down to **Font declarations**. Click **Add bundled Didact Gothic
   font**. With no existing declaration named `default`, Composer assigns
   that identifier automatically. Keep **Face index** at `0`.
3. Check that the **Identifier** is `default` and the row says **Font
   loaded**. If the scene already has a working `default`, reuse it and
   skip adding another row. Duplicate identifiers anywhere in the same
   scene disable that font. After correcting a declaration, use **Reload
   fonts / retry text**.

A Text component stores the identifier `default`. It looks up that name
in the scene's font declarations. Keeping the declaration on **Scene**
lets every sign share it. The declaration is outside **LevelGate**, so
we will check the destination scene's font before inserting the prefab.

### Create the empty parent and three children

Create the following nodes in order. **Reselect LevelGate before creating
each child.** Set all rotations to zero and enter the translations explicitly.
Composer initially places some new nodes in front of the editor camera.

| Select this parent | Choose from Create Node | Name | Local translation | Local scale |
|---|---|---|---|---|
| Physics Domain | Group | `LevelGate` | `(0, 0, -2)` | `(1, 1, 1)` |
| LevelGate | Cube | `visual` | `(0, 0.05, 0)` | `(1, 0.1, 1)` |
| LevelGate | Group | `trigger` | `(0, 1.1, 0)` | `(1, 1, 1)` |
| LevelGate | Text | `text` | `(0, 1.5, 0)` | `(1, 1, 1)` |

**LevelGate** needs only its Transform. Moving it moves all three children
together. The thin cube rests on the floor and reaches Y = 0.1. Only the
cube has a nonuniform scale. If you flattened the parent instead, the
sensor and the lettering would flatten too.

### Color the tile

Select **visual**. Open **Window → Model Properties** if the panel is hidden.
Under **Submeshes**, click **Select All**. A Composer cube has six faces,
each with its own submesh. Changing just the front face would leave the
top unchanged when you look down at the tile.

In the material controls, set the albedo color to green, for example RGBA
`(0.1, 0.9, 0.2, 1)`. Leave the cube without a Collider or Rigid Body.
The floor supports the player. A solid collider on the sensor could prevent
the player from walking through it.

### Configure the sensor

1. Click **trigger** in the tree. Choose **Add Component → Trigger**.
   Set **Shape** to **Box**, **Full box size (m)** to `(1, 2, 1)` and
   **Local offset (m)** to `(0, 0, 0)`. Keep the shape rotation at zero.
2. Under **Detected layers**, click **Activate all**. The Player's
   **Character Controller → Trigger layers** must have at least one layer
   in common with this mask. The preset defaults work here.
3. On that **same trigger node**, add **Switch Level**. Type `lamp`
   into `sceneName` and press Enter to commit the edit.

The sensor's centre is at Y = 1.1 and half its height is 1 m. Its lower
face starts at Y = 0.1, exactly on top of the tile. The player's capsule
can enter the sensor from the side. The overlap begins as soon as the
capsule touches the volume, so the transition can occur before the camera
reaches the centre of the tile.

### Label the destination

Select **text**. Scroll to **Text paragraph** and replace `Hello World`
with `lamp` in **Content**. Choose `default` in **Declared fonts**. Verify
that **Font identifier** also reads `default`.

| Section | Setting | Suggested value |
|---|---|---|
| Text paragraph | Paragraph width / Paragraph height | `512` / `256` |
| Text paragraph | Font size (logical) | `96` |
| Text paragraph | Horizontal alignment / Vertical alignment | Center / Center |
| Text rectangle | Preserve logical paragraph aspect | Enabled |
| Text rectangle | World height | `0.6` |
| Text rectangle | Pivot X / Pivot Y | `0.5` / `0.5` |

The logical size controls how the letters fit inside the paragraph.
**World height** controls the size of the whole rectangle in the scene.
At this aspect ratio the sign is 1.2 m wide. Its readable front faces
+Z. The preset player starts at Z = 3 and looks toward −Z, so the sign
faces the approaching player. If the lighting makes it hard to read, use
**Select text material** and choose a contrasting albedo and **Unlit**
in Model Properties.

**Save the scene now.** The word `lamp` appears in two independent places.
**Content** tells the person playing where the tile goes. `sceneName` tells
Player what to open. Changing one leaves the other untouched.

To check the code against the saved data, open `loader/loader.json` in a
text editor and search for `workshop.SwitchLevelComponent`. The same
component record should contain `"sceneName": "lamp"`. Finding the word
`lamp` only in the Text component would explain a sign that looks right
while the tile does nothing.

## 6. Walk from `loader` to `lamp` in Player

1. Close Composer after saving. Launch **bg2e_player** from the same
   project configuration. The generated executable is named **Workshop**.
   On Linux x86-64 Debug, for example, run
   `./bin/linux_x86_64_Debug/Workshop` from the project root.
2. Look for the green tile ahead and the word `lamp` above it. Walk
   straight forward with **W**. Release the key as the transition begins.
3. Check that the workshop from part 3 appears and you can move around it.
   The player uses the destination's saved starting position. Close Player.

**Use Player for this test even if you normally preview everything in
Composer.** Only SDK Player and packaged Player handle the queued request.
Composer Simulation can test walking and overlaps, but it returns
`NotSupported` for scene switching. The standalone Player also lacks this
project transition service.

For an optional check of the filter, fire a ball through the return tile
after section 8 if your `lamp` scene has the launcher. A projectile does
not carry **First Person Controller**, so it cannot change the scene.

## 7. Save the complete branch as a library prefab

Reopen Workshop's Composer. It starts in `loader` again because a runtime
transition leaves the startup configuration unchanged.

1. Choose **Window → Workspace → Library**. In the bottom catalog, use
   **Up** as needed to reach the catalog root. Clear any search filter.
2. In the right-hand **Library Inspector**, choose **Scene**. If you had a
   catalog material selected, this tab sits beside **Material**. Expand
   **Scene → Physics Domain → LevelGate** and click **LevelGate** once
   without Shift.
3. In **Library Properties**, verify the path
   `Scene / Physics Domain / LevelGate`, root `LevelGate` and **Descendants: 3**. Inspect the children
   if needed, then select **LevelGate** again. The Library tree is read-only.
   Switch to the Scene workspace to correct any properties.
4. In the catalog's **Edit** menu, choose **Add From Scene → As Prefab**.
   Look for the new **LevelGate** entry. If the command is disabled, clear
   any multiple selection by clicking the one **LevelGate** row.

The empty parent is what groups the visual, sensor and sign into one
reusable unit. **As Model** exports geometry from a drawable owner. It
would leave out the trigger behavior and the text. **As Prefab** captures
the branch, preserves the component settings and lets the catalog supply
the cube geometry. The catalog is saved independently of the scene.

## 8. Open `lamp` and build the return trip

1. Return to **Window → Workspace → Scene**. Choose **File → Open Project
   Scene → lamp**. This SDK shortcut opens `lamp` immediately while keeping
   `loader` as the startup scene for both hosts. There is no need to change
   Project Settings or restage the project.
2. Select the destination's scene root. Check for a working `default` font.
   If absent, repeat **Add Component → Text Fonts** and **Font declarations
   → Add bundled Didact Gothic font** as in section 5. Reuse an existing
   declaration if one is already present.
3. Select the **Physics Domain** that contains the first-person player.
   Show **Window → Library Panel** if necessary. At the catalog root,
   select **LevelGate** and choose **Insert Model**. Composer uses this
   command for both library models and prefabs. Expand the inserted branch
   and verify all three children are present under **LevelGate**.
4. Set the inserted **LevelGate** translation to `(3, 0, -3)`, rotation to
   zero and scale to one. This position is to the right of the original
   workshop's central display. If you customized the room, choose a clear
   patch of floor in front of the player. Keep the sensor away from the
   spawn point so arriving does not immediately send you back.
5. Select **LevelGate → trigger**. Change **Switch Level → sceneName**
   from `lamp` to `loader`. Leaving `lamp` here would request a reload
   of the scene you are already in.
6. Select **LevelGate → text**. Change **Text paragraph → Content** to
   `loader`. Check the sign, then choose **File → Save**.

Insertion creates independent nodes. Editing this placement leaves both
the catalog prefab and the original `loader` tile pointing to `lamp`.

### Verify the round trip

Close Composer, launch Workshop's Player again and walk onto the first tile.
In `lamp`, look to the right for the **loader** sign and walk onto that tile.
You should arrive back at the starting position in `loader`, facing the
**lamp** sign. Walk through once more to verify that the original tile
still works. Neither passage needs another build.

| Symptom | What to check |
|---|---|
| Both project menus are missing | Use the Scene workspace in the Composer built by Workshop. Standalone Composer cannot acquire SDK mode by opening a scene. |
| Project Settings reports mismatched directories | Check `content/scene/scene-config.json` and its relative `searchPath`. Build `stage_scene` for the active configuration and click **Retry**. |
| Player opens the wrong room at launch | Set **Player scene** to `loader` and click **Apply** in the matching build. Opening a document from the quick menu only affects the editor. |
| The tile is visible but the sign is blank | Check the current scene's `default` declaration, **Font loaded**, text orientation and **Reload fonts / retry text**. |
| Walking across the tile does nothing | Use SDK Player. Check the shared physics domain, matching layer masks, both components on **trigger** and the controller on the overlapping node. Step fully off the tile before trying again. |
| Player reports an invalid or missing scene | Compare `sceneName` with the quick menu, including case. Use just the folder name. If the document fails validation, Player keeps the current simulation. |
| The return trip repeats the same scene | Check the inserted component's `sceneName` independently of the sign. Requesting the current scene reloads it. |

For the complete list of request outcomes and recovery behavior, see
[Project scenes](api/scene/Scene.md#project-scenes).
