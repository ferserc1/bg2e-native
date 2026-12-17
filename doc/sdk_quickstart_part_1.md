# Application SDK quickstart, part 1 — Build Workshop

Build **Workshop**, a small C++20 application in which walking into a zone switches on a lamp. You will create an independent project, use Composer to edit a scene, run it in Player and add two behaviors to its shared plugin. After wiring the lamp, animate a sign in the same scene and preview it in Composer. Sections 8–10 cover optional platform, maintenance and packaging tasks.

This guide uses **CLion**. You can also use **Visual Studio Code with CMake Tools** or another CMake IDE. The generated presets, targets and source files are the same. Each IDE step has a terminal equivalent. CMake configures, builds and stages files. For editing, debugging and running the result, the terminal instructions also use a text editor, debugger or the executable itself.

1. [Prepare the two project directories](#1-prepare-the-two-project-directories)
2. [Create Workshop](#2-create-workshop)
3. [Build and launch both hosts](#3-build-and-launch-both-hosts)
4. [Choose the startup scene](#4-choose-the-startup-scene)
5. [Write a light trigger](#5-write-a-light-trigger)
6. [Connect the trigger in Composer](#6-connect-the-trigger-in-composer)
7. [Animate a Workshop sign](#7-animate-a-workshop-sign)
8. [Build on another platform](#8-build-on-another-platform)
9. [Optional maintenance for an existing project](#9-update-an-existing-project)
10. [Package the Player](#10-package-the-player)
11. [Troubleshooting](#11-troubleshooting)

## 1. Prepare the two project directories

Keep two separate directories. Examples below use sibling directories under `Projects`.

| Directory | What you do there |
|---|---|
| `bg2e-native/` (engine root) | Run Create, Add platform and Update. These scripts compile the engine for the current machine. |
| `Workshop/` (application root) | Edit the application, build the plugin and hosts against the installed SDK, and package the product. Daily development needs only this directory and the native tools. |

**Composer** is the editor. **Player** runs your saved scene. Both hosts load the same application plugin at startup. The SDK supplies precompiled engine libraries. The application owns the plugin, content, editor extensions, product settings and customizable host sources.

### Native prerequisites

Install CMake 3.23 or newer, a C++20 compiler, Vulkan SDK with `glslang`, SDL2 and GLM. On Windows and macOS include SDL2, GLM and Vulkan Memory Allocator in the SDK installation. Install Git if you use it to transfer the project. Follow the [engine requirements](../README.md#requirements) for the full native dependencies.

| System | SDK export and packaging | Application development |
|---|---|---|
| macOS | Xcode with the Metal tools, macOS deployment target 26.0. Install SDL2 in the Vulkan SDK. | Use Xcode for native file dialogs. Ninja is an option for development with CLion, but native dialogs can fail. |
| Linux | Ninja, a compatible C++ toolchain and GTK 3 development files | Ninja |
| Windows x64 | Visual Studio 2022 with the C++ desktop workload, Windows SDK and x64 tools | Visual Studio 17 2022 generator, x64, MSVC |

**CLion.** Under **Settings → Build, Execution, Deployment → Toolchains**, select the native compiler and CMake. On Windows choose the Visual Studio toolchain. Use the same compiler version and runtime that produced the SDK. Open the IDE terminal for the scripts below.

**Terminal.** Use a shell with the native tools on `PATH`. On Windows use a VS 2022 developer PowerShell. Verify CMake with `cmake --version`. Replace the sample SDK paths with your installed version. These commands assume that the engine checkout is already at the indicated path.

macOS or Linux, in Bash:

```bash
engine="$HOME/Projects/bg2e-native"
project="$HOME/Projects/Workshop"
case "$(uname -s)" in
  Darwin) export VULKAN_SDK="$HOME/VulkanSDK/1.4.321.1/macOS" ;;
  Linux)  export VULKAN_SDK="$HOME/VulkanSDK/1.4.321.1/x86_64" ;;
esac
cd "$engine"
cmake --version
```

Windows, in PowerShell:

```powershell
$engine = Join-Path $HOME 'Projects\bg2e-native'
$project = Join-Path $HOME 'Projects\Workshop'
$env:VULKAN_SDK = 'C:\VulkanSDK\1.4.321.1'
Set-Location $engine
cmake --version
```

The variables above last for this shell session. Set them again on each machine. A CLion profile may need its own `VULKAN_SDK` cache value even when the terminal finds the SDK.

## 2. Create Workshop

**CLion.** Open the engine root and use its **Terminal**. Run the command for your OS below. The destination's parent directory must exist. Choose a new or empty physical directory outside the engine checkout.

**Terminal.** Run the same command from the engine root. The front ends call CMake in script mode and manage the temporary build and installation. Use the wrappers directly. A normal `cmake --build` of the engine does not create an application project.

```bash
cd "$engine"
./scripts/create_application_project.sh \
  --destination "$project" \
  --name Workshop \
  --id org.example.workshop
```

```powershell
Set-Location $engine
.\scripts\create_application_project.ps1 -Destination $project -Name Workshop -Id org.example.workshop
```

This builds **Debug and Release** and installs both native configurations. For a faster first build append `--configuration Debug` or `-Configuration Debug`. You can [add Release later](#8-build-on-another-platform). Keep engine inputs stable until the script completes. Create checks for changes during the export.

### Script parameters

Use a space between each option and its value. Quote paths containing spaces. Write the flags and values with the capitalization shown. Each option can appear once.

| Bash | PowerShell | When to use it |
|---|---|---|
| `--destination PATH` | `-Destination PATH` | Required for every command. Pass the application root, including the final folder name. Maintenance expects an existing generated project. |
| `--name NAME` | `-Name NAME` | Required for Create only. Player executable basename, 1–64 characters. Begin with an ASCII letter, then use letters, digits, underscores or hyphens. Reserved names such as `bg2e_player`, `Composer` and `plugins` are rejected. |
| `--id ID` | `-Id ID` | Required for Create only. Lowercase reverse DNS, at least two labels, up to 240 characters. Each label starts with a letter, contains letters, digits or hyphens, ends with a letter or digit and has at most 63 characters. |
| `--configuration Debug` or `--configuration Release` | `-Configuration Debug` or `-Configuration Release` | Optional for every operation. Omit for both configurations. The scope of replacement depends on the operation. |
| `--vulkan-sdk PATH` | `-VulkanSdk PATH` | Optional override for `VULKAN_SDK` for this invocation. macOS accepts the SDK version directory or its `macOS` child. Configure the application separately. |
| `--mode add-platform` | `-Mode add-platform` | Use with the update script to build or replace just the requested native configurations on this machine. |
| `--mode update` | `-Mode update` | Use with the update script to refresh the common SDK and replace **all** installed native configurations. One mode is mandatory for maintenance. |
| `--keep-composer` | `-KeepComposer` | Update only. Preserve the current Composer sources and their comparison baseline. Takes no value. |
| `--keep-player` | `-KeepPlayer` | Update only. Preserve the current Player sources and their comparison baseline. Combine with the Composer switch to keep both. |

### Inspect the result

**CLion.** Choose **File → Open** and select `Workshop/` as the CMake project. Open the top-level `CMakeLists.txt`, rather than one inside `apps/`. Check the Project view against the table.

**Terminal.** Change to the application root with `cd "$project"` in Bash or `Set-Location $project` in PowerShell. Run:

```sh
cmake -E cat application.json
cmake -E cat sdk/version.json
cmake --list-presets
```

| Path | Contents and ownership |
|---|---|
| `application.json` | Product name, display title, ID, version and icon basename. Keep the product ID stable. The generated module ID is `org.example.workshop.plugin`. |
| `plugin/src/ApplicationPlugin.cpp` | Plugin entry point. The initial empty component registration is valid. |
| `content/scene/` | Startup configuration and editable starter scene. Only Create seeds these files. |
| `content/assets/`, `content/shaders/` | Application assets and compiled shaders. |
| `shared/`, `editor/` | Interfaces shared by Composer and the module, and Composer-only tools, respectively. |
| `apps/composer/`, `apps/player/` | Host sources. Update checks selected hosts for local changes before replacing them. |
| `sdk/baseline/` | Pristine copies of the hosts for conflict detection. Keep them with the project. |
| `sdk/include/`, `sdk/assets/`, `sdk/version.json`, `cmake/sdk/`, `licenses/` | Common SDK files managed by Update. |
| `sdk/platforms/<os>_<architecture>_<configuration>/` | One native engine installation with generated headers, libraries, shaders and build records. |
| `build/`, `bin/`, `dist/` | Local CMake trees, runnable development files and distribution artifacts, respectively. |

Check that the directories under `sdk/platforms/` correspond to the current OS, CPU and configurations. For example, on Apple Silicon a default Create produces `macos_arm64_Debug` and `macos_arm64_Release`.

## 3. Build and launch both hosts

The rest of the build commands run in **Workshop**. Choose one preset per build tree. With a Debug-only SDK, start with a Debug preset.

| Platform | Debug preset | Release preset |
|---|---|---|
| macOS with Xcode | `macos-debug` | `macos-release` |
| macOS with Ninja | `macos-ninja-debug` | `macos-ninja-release` |
| Linux | `linux-debug` | `linux-release` |
| Windows | `windows-debug` | `windows-release` |

### Configure

**CLion.** Under **Settings → Build, Execution, Deployment → CMake**, enable the matching configure preset as a profile. If using a manual profile, select the generator above, the matching build type and a dedicated build directory. Set `-DVULKAN_SDK=/absolute/path/to/sdk` in CMake options if necessary. Choose **Tools → CMake → Reload CMake Project**. Look for `Native SDK` in the configure output.

**Terminal.** Set `preset` once, then reuse it in the commands below. The generated configure and build presets have matching names. Presets use `build/<preset-name>/`. Bash and PowerShell both expand `"$preset"`.

```bash
cd "$project"
case "$(uname -s)" in
  Darwin) preset=macos-debug ;;
  Linux)  preset=linux-debug ;;
esac
cmake --preset "$preset" -DVULKAN_SDK="$VULKAN_SDK"
```

```powershell
Set-Location $project
$preset = 'windows-debug'
cmake --preset "$preset" "-DVULKAN_SDK=$env:VULKAN_SDK"
```

To use an existing CLion build directory instead of a preset, substitute its actual path and run `cmake -S . -B cmake-build-debug` followed by `cmake --build cmake-build-debug --config Debug --target bg2e_composer`. Keep the generator and compiler that configured that directory. Use a fresh directory when switching generators.

### Compile

**CLion.** Select the Debug profile. Build the **bg2e_composer** and **bg2e_player** targets. Select the target, then use **Build**. The initial builds also compile and deploy `application_plugin`.

**Terminal.**

```sh
cmake --build --preset "$preset" --target bg2e_composer
cmake --build --preset "$preset" --target bg2e_player
```

### Run

**CLion.** Select the **bg2e_composer** CMake Application configuration and click **Run**. Close it and run **bg2e_player**. If needed, create a CMake Application configuration with the matching target and executable.

**Terminal.** Launch the output of the build above. The target `bg2e_player` produces an executable named `Workshop`. Adapt the architecture and configuration to the actual directory under `bin/`. Run one command at a time.

```bash
# macOS arm64
open bin/macos_arm64_Debug/bg2e_composer.app
open bin/macos_arm64_Debug/Workshop.app

# Linux x86_64
./bin/linux_x86_64_Debug/bg2e_composer
./bin/linux_x86_64_Debug/Workshop
```

```powershell
.\bin\windows_x86_64_Debug\bg2e_composer.exe
.\bin\windows_x86_64_Debug\Workshop.exe
```

**Checkpoint.** Composer opens the starter using the editor camera. Player starts in first person. The red cube should fall onto the floor. If either host reports a missing application plugin, close both and build `deploy_plugins` before trying again.

## 4. Choose the startup scene

Keep the starter intact. Make a separate scene called `lamp`.

**CLion.** In the Project view copy `content/scene/default` to `content/scene/lamp` and rename the copied `default.json` to `lamp.json`. Keep its models beside it. Edit `content/scene/scene-config.json` as shown below. Build the **stage_scene** target.

**Terminal.** Run the copy once in a new project. If `lamp/` already exists, inspect it before copying. Use a text editor to save the JSON below.

```sh
cmake -E copy_directory content/scene/default content/scene/lamp
cmake -E rename content/scene/lamp/default.json content/scene/lamp/lamp.json
```

```json
{
  "defaultEditScene": "lamp",
  "defaultSimulationScene": "lamp"
}
```

```sh
cmake --build --preset "$preset" --target stage_scene
```

Restart the hosts. Composer opens `lamp/lamp.json`. Player reads the saved simulation scene. To work on `lamp` while launching the starter in Player, set only `defaultSimulationScene` back to `default` and stage again. Composer's **Simulation** always uses the current document, including unsaved edits.

- A role selects a folder and a JSON file with the same stem. An optional `"searchPath": "levels"` would select `content/scene/levels/lamp/lamp.json`.
- With a missing or empty role, Composer keeps its new document or Player offers the folder picker. An invalid configured path produces an error. See [startup lookup order](api/scene/Scene.md#startup-scenes).
- Development builds stage a configuration pointing back to your content. Edit the source configuration, not the generated copy in `bin/`. Saving an existing scene only requires reloading it or restarting Player.

## 5. Write a light trigger

A scene is a tree of **nodes**. A node groups the components that describe one object. Its parent determines where the object sits in the hierarchy. For example, a lamp can have a Transform for its placement and a Light for its illumination. A component can provide behavior too. In this exercise the zone has two components on the same node. One detects a visitor and the other decides what happens to the lamp.

A **callback** is a method the engine invokes when an event occurs. When two objects begin to overlap a trigger, the engine delivers an entry callback. Remaining inside the volume keeps the lamp lit without having to search for the player every frame. Leaving the volume produces the corresponding exit callback.

The lamp lives on a separate node. Composer assigns each node a persistent identifier (UUID). Saving that string lets a component find the same lamp after reopening a scene, when its C++ memory address will have changed.

The built-in **Trigger** component detects overlap. Your **Light Trigger** component listens on the same node and controls a different node through its UUID. You will expose three reversible settings in Composer and keep gameplay in simulation callbacks.

| Setting | Meaning | Starting value |
|---|---|---|
| `target` | UUID of the node carrying the Light component | Empty until assigned |
| `active` | Allow entry to turn the lamp on | `true` |
| `intensity` | Brightness on entry, clamped to 0–100 | `30` |

Close both hosts. Workshop assumes one player and one trigger controlling the lamp. In the starter scene, the player is the only character with a **First Person Controller**. On both entry and exit, `isPlayer()` checks the overlapping node for that component. You can rename the character freely. If your application uses a different controller to identify the player, check for that component instead.

### Create the source files

**CLion.** In `plugin/src` create `LightTrigger.hpp` and `LightTrigger.cpp`. If CLion offers to edit the target's source list, decline. The generated project already collects files in this directory.

**Terminal.** Create the files, then use your text editor for the listings below. Keep the project's license header above each listing, following `ApplicationPlugin.cpp`.

```sh
cmake -E touch plugin/src/LightTrigger.hpp plugin/src/LightTrigger.cpp
```

#### `plugin/src/LightTrigger.hpp`

The type string `workshop.LightTrigger` is written to scene files. Keep it stable even if you change the inspector label. The getters and setters operate only on authored values.

```cpp
#pragma once

#include <bg2e/scene/Component.hpp>
#include <bg2e/plugin/ComponentRegistrar.hpp>
#include <string>
#include <algorithm>
#include <cmath>

namespace workshop {

using bg2e::scene::Node;

class LightTrigger final : public bg2e::scene::Component {
  public:
    BG2E_COMPONENT_TYPE_NAME("workshop.LightTrigger")

    std::string target() const
    {
        return _target;
    }
    void setTarget(std::string value)
    {
        _target = value;
    }
    bool active() const
    {
        return _active;
    }
    void setActive(bool value)
    {
        _active = value;
    }
    float intensity() const
    {
        return _intensity;
    }
    void setIntensity(float value)
    {
        _intensity = std::isfinite(value) ? std::clamp(value, 0.0f, 100.0f) : _intensity;
    }

    std::shared_ptr<Component> clone() const override;
    std::shared_ptr<bg2e::json::JsonNode> serialize(const std::filesystem::path& path) override;
    std::shared_ptr<bg2e::json::JsonNode> serializeReferences(const std::filesystem::path& path) override;
    void deserialize(std::shared_ptr<bg2e::json::JsonNode> data, const std::filesystem::path&) override;

    void simulationStarted() override;
    void onTriggerEnter(std::weak_ptr<Node>, std::weak_ptr<Node> peer) override;
    void onTriggerExit(std::weak_ptr<Node>, std::weak_ptr<Node> peer) override;

  private:
    void switchLight(bool on);

    std::string _target = "";
    bool _active = true;
    float _intensity = 30.0f;
};

void registerLightTrigger(bg2e::plugin::ComponentRegistrar& registrar);

}
```

#### `plugin/src/LightTrigger.cpp`

Three operations bring the lamp behavior to life. When **duplicating** a node, the engine calls `clone()` to obtain an independent component with the same settings. When **saving** the scene, it asks the component for a JSON representation. When **loading** the scene, it creates the registered C++ type and passes its JSON to `deserialize()`. The trigger can therefore remember the lamp's UUID and intensity across launches. The serialization methods return data to the scene writer, which handles the file.

In the code below, `serializeReferences()` can reuse `serialize()` because a string, a flag and a number describe the whole behavior. At simulation startup the component resolves the saved UUID in its own scene and switches the lamp off. Entry switches it on, and exit switches it off. If the target cannot be found or has no Light component, the callback leaves the scene unchanged.

```cpp
#include <LightTrigger.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/reflection/Builder.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/Scene.hpp>

namespace workshop {
namespace {

bool isPlayer(std::weak_ptr<bg2e::scene::Node> peer)
{
    auto node = peer.lock();
    return node && node->getComponent<bg2e::scene::FirstPersonControllerComponent>() != nullptr;
}

}

std::shared_ptr<bg2e::scene::Component> LightTrigger::clone() const
{
    auto copy = std::make_shared<LightTrigger>();
    copy->_target = _target;
    copy->_active = _active;
    copy->_intensity = _intensity;
    copy->setPriority(priority());
    copy->setIgnoreSerialization(ignoreSerialization());
    return copy;
}

std::shared_ptr<bg2e::json::JsonNode> LightTrigger::serialize(const std::filesystem::path& path)
{
    auto data = Component::serialize(path);
    data->objectValue()["target"] = bg2e::json::JSON(_target);
    data->objectValue()["active"] = bg2e::json::JSON(_active);
    data->objectValue()["intensity"] = bg2e::json::JSON(_intensity);
    return data;
}

std::shared_ptr<bg2e::json::JsonNode> LightTrigger::serializeReferences(const std::filesystem::path& path)
{
    return serialize(path);
}

void LightTrigger::deserialize(std::shared_ptr<bg2e::json::JsonNode> data, const std::filesystem::path&)
{
    deserializeCommon(data);
    bg2e::json::ObjectReader reader(data);
    setTarget(reader.getString("target").value_or(_target));
    setActive(reader.getBool("active").value_or(_active));
    setIntensity(reader.getNumber("intensity").value_or(_intensity));
}

void LightTrigger::simulationStarted()
{
    switchLight(false);
}

void LightTrigger::onTriggerEnter(std::weak_ptr<Node>, std::weak_ptr<Node> peer)
{
    if (_active && isPlayer(peer))
    {
        switchLight(true);
    }
}

void LightTrigger::onTriggerExit(std::weak_ptr<Node>, std::weak_ptr<Node> peer)
{
    if (isPlayer(peer))
    {
        switchLight(false);
    }
}

void LightTrigger::switchLight(bool on)
{
    auto* current = scene();
    auto* node = current ? current->findTarget(_target) : nullptr;
    if (node && node->light())
    {
        node->light()->light().setIntensity(on ? _intensity : 0.0f);
    }
}

void registerLightTrigger(bg2e::plugin::ComponentRegistrar& registrar)
{
    bg2e::reflection::TypeInfoBuilder<LightTrigger> type(LightTrigger::staticTypeName());
    type.displayName("Light Trigger");
    type.property("target", &LightTrigger::target, &LightTrigger::setTarget);
    type.property("active", &LightTrigger::active, &LightTrigger::setActive);
    type.property("intensity", &LightTrigger::intensity, &LightTrigger::setIntensity);
    registrar.registerEditableComponent<LightTrigger>(type.build());
}

}
```

The key line is `current->findTarget(_target)`. Composer creates an independent simulation tree with the same node IDs. Looking up the UUID in the component's own scene changes the preview lamp. The returned pointer is borrowed. Resolve it again if the tree changes. See [Scene lookup](api/scene/Scene.md#find-a-node-by-uuid).

The last function in the listing uses **reflection**. It describes a C++ property by giving the engine its name, getter and setter. Composer can then choose a suitable control and use the setter when someone edits the field. The JSON methods above determine what survives saving and reopening. When adding a persistent editable setting, wire it into both places.

### Register the component

**CLion.** Open `plugin/src/ApplicationPlugin.cpp`. **Terminal.** Open that same file with your editor. You can inspect the generated entry point with `cmake -E cat plugin/src/ApplicationPlugin.cpp`.

Add this include with the other includes, outside the anonymous namespace:

```cpp
#include <LightTrigger.hpp>
```

Replace the empty `registerComponents` implementation inside `ApplicationPlugin` with:

```cpp
    void registerComponents(bg2e::plugin::ComponentRegistrar& registrar,
        const bg2e::plugin::PluginLoadContext&) override
    {
        workshop::registerLightTrigger(registrar);
    }
```

Keep the existing `info()`, plugin ID and `BG2E_DEFINE_PLUGIN(ApplicationPlugin)`. The registration helper supplies a factory and reflection metadata through `registerEditableComponent`. This lets Composer add, remove and edit the component with undo support. You do not need an editor extension for these properties. See [editing application components](api/scene/ComponentEditing.md).

### Reload and deploy

**CLion.** Reload the CMake project after adding the files. Select **deploy_plugins** and build it in the same profile as both hosts. Then run **bg2e_composer**.

**Terminal.** From Workshop, reconfigure once to discover the new source files and deploy the module. Launch Composer using the command in [Run](#run).

```sh
cmake --preset "$preset"
cmake --build --preset "$preset" --target deploy_plugins
```

On macOS this refreshes the module inside both app bundles. Linux and Windows share the output plugin directory. The plugin is discovered at startup. Close the processes before replacing it and restart them afterward. For later changes inside an existing component, building `deploy_plugins` is normally sufficient.

## 6. Connect the trigger in Composer

These steps edit the scene in Composer, regardless of how you launched it. The terminal build produces the same editor.

1. Verify that `lamp/lamp.json` is open. Keep the starter's **Physics Domain**, **Player**, camera and floor. Check that the player node has both **Character Controller** and **First Person Controller**.
2. Select **Physics Domain**, then choose **Create Node → Light**. Rename the new node `Amber lamp`. Use a point light, set a warm color and position it at `(0, 2, -3)`. Select the lamp node and click **Copy ID** beside **Node ID**.
3. Select **Physics Domain** again and choose **Create Node → Group**. Name it `Light zone`. Set its translation to `(0, 1, -2.5)`. Leave rotation at zero and scale at one.
4. On **Light zone**, use **Add Component → Trigger**. Select **Box**, set **Full box size (m)** to `(6, 3, 2)` and keep the local offset at zero. Under **Detected layers**, choose **Activate all** for this first test. The character's **Trigger layers** must overlap the detected mask.
5. On the **same zone node**, use **Add Component → Light Trigger**. Paste the lamp's UUID into `target`. Enable `active` and set `intensity` to `30`. The built-in Trigger supplies the volume. The plugin supplies the response.
6. Save. Choose **Window → Workspace → Simulation**. Walk forward with **W** from the spawn point toward negative Z. Stop near `z = -2.5`. The floor should light up. Back out with **S** and the light should go out. Press **Escape** to stop. The original lamp settings should return.
7. Save any edits, close Composer and launch Player. Repeat the walk. Set `active` to false in Composer, save and restart Player to check that scene edits take effect without recompilation.

**After importing or duplicating a scene branch**, check every component that stores a node UUID. The new nodes get fresh IDs, while string properties retain their old values. A trigger can silently control the original lamp or find nothing. Copy the new lamp's ID, update `target`, save and test again. Opening the existing document preserves its saved IDs. See [imported references](apps/draw_composer.md#node-ids-and-imported-references).

Once the lamp responds in Composer and Player, continue with [Animate a Workshop sign](#7-animate-a-workshop-sign).

### Optional alternative: filter overlaps with trigger layers

Trigger layers let you choose which objects can activate a zone in Composer, even when several characters use the same controller. The physics system delivers overlap events only when **Trigger layers** and **Detected layers** share at least one bit.

To reserve layer **1** (the first button in Composer, mask `0x00000001`) for player interactions:

1. On the player, enable **1** under **Character Controller → Trigger layers**. Keep any other layers needed by other zones.
2. On **Light zone**, choose **Trigger → Detected layers → Deactivate all**, then enable only **1**.
3. Clear **1** under **Rigid Body → Trigger layers** on every other rigid body in the scene. Clear it on any other character controllers that should stay outside this group.

The example keeps `isPlayer()`, so both filters apply. If layer membership alone defines who can activate the lamp, you can omit the `isPlayer(peer)` checks in both callbacks. Keep the `_active` check on entry. You can then change which character activates the lamp by editing the scene masks alone.

### Debug the component

**CLion.** Select the Debug profile. Put a breakpoint in `LightTrigger.cpp` inside `onTriggerEnter` or `switchLight`. Debug **bg2e_player** or debug **bg2e_composer** and enter Simulation. The module loads after the process starts. Inspect `_target`, `current` and `node` when the character enters.

**Terminal.** Rebuild the Debug module with `cmake --build --preset "$preset" --target deploy_plugins`. Start a native debugger on the executable. For example, on Apple Silicon:

```sh
lldb bin/macos_arm64_Debug/Workshop.app/Contents/MacOS/Workshop
```

```text
(lldb) breakpoint set --name 'workshop::LightTrigger::switchLight'
(lldb) run
(lldb) frame variable _target
(lldb) continue
```

The first hit in `switchLight` turns the lamp off at startup. Continue and walk into the zone. If `onTriggerEnter` never fires, check the domain, box position and layer masks. If it fires but the light stays off, verify that the overlapping node has a **First Person Controller**, then check `active`, the target UUID and the lamp's Light component.

### Decide what to rebuild

Close the affected processes first. In CLion select each listed build target in turn. The terminal commands assume an already configured project.

| Change | CLion | Terminal |
|---|---|---|
| Saved scene data | Restart Player or reopen the document | Relaunch the [executable](#run). No CMake step. |
| Startup configuration | Build **stage_scene** | `cmake --build --preset "$preset" --target stage_scene` |
| Plugin behavior or reflection | Build **deploy_plugins** | `cmake --build --preset "$preset" --target deploy_plugins` |
| Editor-only tool | Build **bg2e_composer** | `cmake --build --preset "$preset" --target bg2e_composer` |
| Player code | Build **bg2e_player** | `cmake --build --preset "$preset" --target bg2e_player` |
| Interface shared by plugin and editor | Build **bg2e_composer** and **deploy_plugins** | `cmake --build --preset "$preset" --target bg2e_composer deploy_plugins` |
| Engine implementation, headers or ABI | Run Update, reload CMake and rebuild all consumers | Follow [Update](#9-update-an-existing-project) |

## 7. Animate a Workshop sign

Open the same Workshop project. The next component rotates a sign about X, Y or Z and moves its center back and forth along the same axis. Attach it directly to the sign. Its only dependency is the Transform on that node, so there is no target UUID to copy.

With the defaults, the sign makes one full revolution in four seconds and one complete oscillation per second. Its center moves half a scene unit to either side of the starting position. You will expose the axis as an enum selector, the three numeric settings with their units, and a **Preview** checkbox for editing.

### Declare the component in `plugin/src/AxisMotion.hpp`

Close Composer and Player. Create `AxisMotion.hpp` and `AxisMotion.cpp` beside the Light Trigger files in `plugin/src`. Start each file with the same project license header. The header declares the component and the registration function that the plugin entry point calls.

```cpp
#pragma once

#include <bg2e/math/glm.hpp>
#include <bg2e/plugin/ComponentRegistrar.hpp>
#include <bg2e/scene/Component.hpp>
#include <filesystem>
#include <memory>
#include <vector>

namespace workshop {

class AxisMotion final : public bg2e::scene::Component {
  public:
    BG2E_COMPONENT_TYPE_NAME("workshop.AxisMotion")

    enum class Axis { X = 0, Y = 1, Z = 2 };

    Axis axis() const;
    void setAxis(Axis value);
    float angularSpeed() const;
    void setAngularSpeed(float value);
    float frequency() const;
    void setFrequency(float value);
    float amplitude() const;
    void setAmplitude(float value);
    bool preview() const;
    void setPreview(bool value);

    std::shared_ptr<Component> clone() const override;
    std::shared_ptr<bg2e::json::JsonNode> serialize(
        const std::filesystem::path& path) override;
    std::shared_ptr<bg2e::json::JsonNode> serializeReferences(
        const std::filesystem::path& path) override;
    void deserialize(std::shared_ptr<bg2e::json::JsonNode> data,
        const std::filesystem::path&) override;
    void collectDependencyIssues(
        const bg2e::scene::ComponentValidationContext& context,
        std::vector<bg2e::scene::ComponentIssue>& issues) const override;
    void update(float delta) override;

    void simulationStarted() override;
    void simulationUpdate(float delta) override;
    void simulationStopped() noexcept override;

  protected:
    void willRemoveFromNode(bg2e::scene::Node*) override;

  private:
    Axis _axis = Axis::Y;
    float _angularSpeed = 90.0f;
    float _frequency = 1.0f;
    float _amplitude = 0.5f;
    bool _preview = false;

    std::weak_ptr<Component> _target;
    glm::mat4 _base{1.0f};
    float _angle = 0.0f;
    float _phase = 0.0f;

    void restore() noexcept;
    void advance(float delta);
};

void registerAxisMotion(bg2e::plugin::ComponentRegistrar& registrar);

} // namespace workshop
```

### Implement the component in `plugin/src/AxisMotion.cpp`

Append the following C++ blocks to this source file in order. The first opens the Workshop namespace and the registration block closes it.

```cpp
#include <AxisMotion.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/reflection/Builder.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace workshop {
```

#### Implement the settings and clone

Use an explicit integer for each axis so the file format survives a reordering of the choices. Rotation is signed in degrees per second. Oscillation speed is frequency in cycles per second (Hz). Amplitude is the maximum distance from the center, half the total travel. The preview switch starts off.

```cpp
AxisMotion::Axis AxisMotion::axis() const
{
    return _axis;
}

void AxisMotion::setAxis(Axis value)
{
    _axis = value == Axis::X || value == Axis::Z ? value : Axis::Y;
}

float AxisMotion::angularSpeed() const
{
    return _angularSpeed;
}

void AxisMotion::setAngularSpeed(float value)
{
    _angularSpeed = value;
}

float AxisMotion::frequency() const
{
    return _frequency;
}

void AxisMotion::setFrequency(float value)
{
    _frequency = std::max(0.0f, value);
}

float AxisMotion::amplitude() const
{
    return _amplitude;
}

void AxisMotion::setAmplitude(float value)
{
    _amplitude = std::max(0.0f, value);
}

bool AxisMotion::preview() const
{
    return _preview;
}

void AxisMotion::setPreview(bool value)
{
    _preview = value;
}

std::shared_ptr<bg2e::scene::Component> AxisMotion::clone() const
{
    auto copy = std::make_shared<AxisMotion>();
    copy->_axis = _axis;
    copy->_angularSpeed = _angularSpeed;
    copy->_frequency = _frequency;
    copy->_amplitude = _amplitude;
    copy->_preview = _preview;
    copy->setPriority(priority());
    copy->setIgnoreSerialization(ignoreSerialization());
    return copy;
}
```

### Save and restore the settings

Suppose you choose **Z**, set the rotation speed to **45 deg/s** and save Workshop. When Player opens the scene tomorrow it needs those choices to construct the sign. Serialization turns the live component's settings into a JSON object. Deserialization reads that object back into a fresh component.

| Method | When it is used | What Axis Motion does |
|---|---|---|
| `serialize(path)` | A caller requests the component's ordinary serialized representation. | Start with `Component::serialize(path)`, which writes the stable type name and component priority. Add the five authored settings. |
| `serializeReferences(path)` | The scene writer walks the graph to save the scene description, including references to any external assets. This path must work without opening assets or using a graphics device. | Return `serialize(path)`. The sign's settings are already plain data, so its ordinary representation also satisfies the scene writer. |
| `deserialize(data, path)` | The loader reads the saved type, obtains a new component from the factory and gives it this JSON object. | Call `deserializeCommon(data)` to restore priority, then read each property through its setter. A missing field receives the documented default. |

Why two ways to write? Consider a component that uses a texture. A scene save can record the path to the texture while leaving its image file untouched. An export that also produces asset files can require additional work. The separate `serializeReferences()` contract lets the scene writer request precisely the first operation. “References” still includes all the settings needed to reconstruct the component. On the reading side there is one `deserialize()` method. A component that needs actual resources can resolve them later in `loadResources()`. The `path` argument supplies the base directory for relative asset paths.

For the sign, the saved axis is the integer `2` for Z and the saved angular speed is `45`. The current wave phase and cached starting matrix belong to one playback session. A new session starts from the node's Transform and uses the settings restored below.

```cpp
std::shared_ptr<bg2e::json::JsonNode> AxisMotion::serialize(
    const std::filesystem::path& path)
{
    using bg2e::json::JSON;
    auto data = Component::serialize(path);
    auto& fields = data->objectValue();
    fields["axis"] = JSON(static_cast<int>(_axis));
    fields["angularSpeed"] = JSON(_angularSpeed);
    fields["frequency"] = JSON(_frequency);
    fields["amplitude"] = JSON(_amplitude);
    fields["preview"] = JSON(_preview);
    return data;
}

std::shared_ptr<bg2e::json::JsonNode> AxisMotion::serializeReferences(
    const std::filesystem::path& path)
{
    return serialize(path);
}

void AxisMotion::deserialize(std::shared_ptr<bg2e::json::JsonNode> data,
    const std::filesystem::path&)
{
    deserializeCommon(data);
    bg2e::json::ObjectReader reader(data);
    setAxis(static_cast<Axis>(reader.getInteger<int>("axis").value_or(1)));
    setAngularSpeed(reader.getNumber("angularSpeed").value_or(90.0f));
    setFrequency(reader.getNumber("frequency").value_or(1.0f));
    setAmplitude(reader.getNumber("amplitude").value_or(0.5f));
    setPreview(reader.getBool("preview").value_or(false));
}
```

### Explain a missing Transform in Composer

A component **dependency** is something another component must provide for this one to do its job. Axis Motion calculates a new position and orientation, but the **Transform** on the same node owns the matrix where those values are stored. A parent can place the sign in the scene even when the sign has no Transform of its own. Changing the parent's Transform would also move its other children. Axis Motion therefore requires a local Transform.

Composer lets you assemble a node one component at a time. If you add Axis Motion first, the inspector calls `collectDependencyIssues()` and asks the component to explain what is missing. Inspect `context.node`, the node Composer is checking. If any component there is a Transform (including a derived type), the requirement is satisfied. Otherwise append an issue with a stable code, severity, a message and a suggested repair. The empty last field means this example offers a manual repair. Adding Transform clears the error on the next inspection.

This query only reports the problem. It can run repeatedly while the inspector is open, so leave the graph untouched. The animation code below also checks for a Transform before writing a pose, which lets an incomplete node remain in the scene safely.

```cpp
void AxisMotion::collectDependencyIssues(
    const bg2e::scene::ComponentValidationContext& context,
    std::vector<bg2e::scene::ComponentIssue>& issues) const
{
    for (const auto& component : context.node.orderedComponents())
    {
        if (dynamic_cast<const bg2e::scene::TransformComponent*>(component.get()))
        {
            return;
        }
    }
    issues.push_back({"workshop.axisMotion.transformMissing",
        bg2e::scene::ComponentIssueSeverity::Error,
        "Axis Motion needs a local pose to animate.",
        "Add a Transform to this node.", {}});
}
```

### Animate the Transform during preview and simulation

The sign uses the same motion calculation in two places. The Preview checkbox allows the ordinary scene update to call `advance(delta)` while you edit. Starting simulation enables the gameplay callback for the duration of playback, including in Player. Here `delta` is elapsed time in seconds. At 90 degrees per second, an update covering 1/60 s adds 1.5 degrees.

During playback, `simulationUpdate(delta)` advances the animation once per simulation frame, including frames with zero or several physics steps. Both angular speed and oscillation frequency use seconds, so multiplying by `delta` keeps motion consistent across frame rates. In the editor, the scene visitor calls `update(delta)`. It can also visit the graph during playback, which is why the preview path checks `isSimulating()` before advancing. Otherwise a checked Preview box would double the speed during simulation.

Unchecking Preview restores the starting matrix on the next editor update. Composer creates a separate copy for simulation, so switch Preview off before saving or entering playback when you want to start from the authored pose.

```cpp
void AxisMotion::update(float delta)
{
    auto* current = scene();
    if (current && current->isSimulating())
    {
        return;
    }
    if (_preview)
    {
        advance(delta);
    }
    else
    {
        restore();
    }
}

void AxisMotion::simulationStarted()
{
    restore();
}

void AxisMotion::simulationUpdate(float delta)
{
    advance(delta);
}

void AxisMotion::simulationStopped() noexcept
{
    restore();
}

void AxisMotion::willRemoveFromNode(bg2e::scene::Node*)
{
    restore();
}

void AxisMotion::restore() noexcept
{
    if (auto target = _target.lock())
    {
        if (ownerNode() && target->ownerNode() == ownerNode())
        {
            auto* transform = static_cast<bg2e::scene::TransformComponent*>(target.get());
            transform->setMatrix(_base);
        }
    }
    _target.reset();
}
```

Use the selected axis in **parent coordinates**. Save the original local matrix once. Separate its translation from the linear part before rotating so the object spins around its own origin instead of orbiting the parent origin. Preserve the existing orientation and scale by multiplying the original linear part on the left by the new rotation.

Accumulate angle and phase separately. A full cycle is 2π radians. The displacement at any instant is `amplitude * sin(phase)`. Rebuilding from the starting matrix avoids adding an absolute displacement to the previous frame and drifting away. Wrapping both angles keeps them small during long sessions.

```cpp
void AxisMotion::advance(float delta)
{
    auto* node = ownerNode();
    auto* transform = node ? node->transform() : nullptr;
    if (!transform)
    {
        _target.reset();
        return;
    }
    if (_target.lock().get() != transform)
    {
        _target = transform->weak_from_this();
        _base = transform->matrix();
        _angle = 0.0f;
        _phase = 0.0f;
    }

    constexpr float turn = 2.0f * std::numbers::pi_v<float>;
    _angle = std::fmod(_angle + glm::radians(_angularSpeed) * delta, turn);
    _phase = std::fmod(_phase + turn * _frequency * delta, turn);

    glm::vec3 direction(0.0f);
    direction[static_cast<int>(_axis)] = 1.0f;
    auto linear = _base;
    linear[3] = glm::vec4(0, 0, 0, 1);
    auto pose = glm::rotate(glm::mat4(1.0f), _angle, direction) * linear;
    const auto offset = direction * (_amplitude * std::sin(_phase));
    pose[3] = _base[3] + glm::vec4(offset, 0.0f);
    transform->setMatrix(pose);
}
```

Setting angular speed to zero holds the current angle. Setting frequency to zero freezes the wave at its current phase. Set amplitude to zero to center the object immediately on the next update. Change axis during preview to see both motions switch together.

### Describe the inspector

Finish `AxisMotion.cpp` with the function that registers this editable type in the shared Workshop plugin. The enum options give the inspector three named choices. The numeric labels carry units and the boolean supplies the **Preview** checkbox. The setters enforce nonnegative frequency and amplitude even when values come from a file.

```cpp
void registerAxisMotion(bg2e::plugin::ComponentRegistrar& registrar)
{
    using T = AxisMotion;
    bg2e::reflection::TypeInfoBuilder<T> type(T::staticTypeName());
    type.displayName("Axis Motion");
    type.property("axis", &T::axis, &T::setAxis)
        .displayName("Axis")
        .enumValue("X", T::Axis::X)
        .enumValue("Y", T::Axis::Y)
        .enumValue("Z", T::Axis::Z);
    type.property("angularSpeed", &T::angularSpeed, &T::setAngularSpeed)
        .displayName("Angular speed (deg/s)");
    type.property("frequency", &T::frequency, &T::setFrequency)
        .displayName("Oscillation speed (Hz)").min(0.0);
    type.property("amplitude", &T::amplitude, &T::setAmplitude)
        .displayName("Amplitude (scene units)").min(0.0);
    type.property("preview", &T::preview, &T::setPreview)
        .displayName("Preview");
    registrar.registerEditableComponent<T>(type.build());
}

} // namespace workshop
```

### Register and deploy the plugin

In `plugin/src/ApplicationPlugin.cpp`, add `#include <AxisMotion.hpp>` beside the Light Trigger include. Keep both calls inside the existing override so the lamp continues to work.

```cpp
void registerComponents(bg2e::plugin::ComponentRegistrar& registrar,
    const bg2e::plugin::PluginLoadContext&) override
{
    workshop::registerLightTrigger(registrar);
    workshop::registerAxisMotion(registrar);
}
```

From Workshop, use the same preset as for the lamp. In CLion reload the CMake project and build **deploy_plugins**. From the terminal run:

```sh
cmake --preset "$preset"
cmake --build --preset "$preset" --target deploy_plugins
```

### Put the sign in the lamp scene

1. Open `lamp/lamp.json` in Composer. Select the Physics Domain, create a **Cube**, and rename it **Workshop sign**. Set its translation to `(1.5, 1.5, -3)` and its scale to `(1.2, 0.4, 0.15)`. A wide, thin sign makes its rotation easy to see. Leave it free of rigid bodies so Axis Motion controls its pose.
2. On that cube, choose **Add Component → Axis Motion**. Leave **Preview** off initially. Select **Y**, **90 deg/s**, **1 Hz** and an amplitude of **0.5**. Enable **Preview**. The center should rise and fall while the sign turns around its own center. Choose **X** and watch both motions switch axes. Set amplitude to zero to isolate rotation, then restore it. A negative angular speed reverses the spin.
3. Disable **Preview** and let the next update restore the starting pose. Save, then enter **Window → Workspace → Simulation**. The sign moves even with Preview off because playback calls `simulationUpdate`. Walk into Light zone to check the lamp as well. Stop playback and the authored sign should be back at its starting pose.
4. To see the dependency diagnostic, create a temporary empty group, remove its Transform if present, and add **Axis Motion**. Expand the component in the inspector and read its message. Add **Transform** to that group and the issue clears. Delete the temporary group.
5. Save the lamp scene and launch Player. The sign should animate with the saved axis, speed and amplitude. No editor interaction is required to start it.

Continue with this project in [part 2 — Launch and remove a ball](sdk_quickstart_part_2.md). The [component authoring guide](api/scene/Component.md) also explains the lifecycle contracts and registration in a standalone host.

## 8. Build on another platform

Suppose Workshop was created on macOS and you now need Windows and Linux builds. There are three separate outputs:

1. **Native SDK** under `sdk/platforms/`. The engine's Add platform script builds it on the target machine.
2. **Development binaries** under `bin/`. The generated project's CMake targets link the two hosts and module against that SDK.
3. **Distributable Player** under `dist/`. The generated project's packaging script assembles the Release product.

Run each build on its target OS and CPU. There is no `--platform` argument. A Windows preset on macOS cannot produce the Windows SDK.

### Transfer the project

**CLion.** Commit the application sources and common SDK to your own repository or copy the project to the second machine. On that machine, use the engine checkout's terminal to install the native SDK before opening Workshop. This avoids an initial configure failure when no native directory is present.

**Terminal.** Use your normal checkout or file transfer tool. If using Git, verify what is tracked. Include the root CMake files, presets, `application.json`, `apps/`, `plugin/`, `shared/`, `editor/`, `content/`, `packaging/`, `scripts/`, `cmake/sdk/`, `licenses/` and the common `sdk/` files including `sdk/baseline/`. Preserve empty directories via their `.gitkeep` files. Check ignored file extensions if your assets include OBJ files or binary resources.

These commands maintain projects created with `create_application_project`. For projects originally generated with `create_standalone_project`, use the [standalone workflow](architecture/build_and_distribution.md#distribution-and-external-applications).

The generated `.gitignore` excludes `sdk/platforms/`, `bin/`, `build/` and `dist/`. Leave local IDE caches and absolute-path build directories behind. Git is optional. Do not run Create again on the second machine.

Check the versions from the **engine root** on that machine. The following commands work in Bash and PowerShell after setting `$project` as above.

```sh
cmake -E cat version.json
cmake -E cat "$project/sdk/version.json"
```

All three groups must match exactly, including patch numbers. Compare the engine, SDK and plugin API values recorded when Workshop was created. The product version in `application.json` is independent. A Git commit difference alone does not block Add platform. Prefer the same engine revision for reproducibility. If the versions differ, get the matching engine checkout or deliberately [update the whole project](#9-update-an-existing-project).

### Install the native SDK and build the application

**CLion.** Run the appropriate Add platform command below in the engine terminal. Then open Workshop, enable the new platform's profile, reload CMake and build both hosts. Select **Run** on Player and test the lamp. Repeat with the Release profile.

**Terminal on Windows.** Set `$engine`, `$project` and `$env:VULKAN_SDK` as in step 1. This installs both Windows configurations, then builds the Debug hosts and the Release Player.

```powershell
Set-Location $engine
.\scripts\update_application_project.ps1 -Destination $project -Mode add-platform
Set-Location $project
cmake --preset windows-debug
cmake --build --preset windows-debug --target bg2e_composer bg2e_player
cmake --preset windows-release
cmake --build --preset windows-release --target bg2e_player
.\bin\windows_x86_64_Release\Workshop.exe
```

**Terminal on Linux or macOS.** Set the local variables as in step 1. Choose the appropriate preset prefix and CPU for the output directory.

```bash
cd "$engine"
./scripts/update_application_project.sh --destination "$project" --mode add-platform
cd "$project"
case "$(uname -s)" in
  Darwin) platform=macos ;;
  Linux)  platform=linux ;;
esac
cmake --preset "${platform}-debug"
cmake --build --preset "${platform}-debug" --target bg2e_composer bg2e_player
cmake --preset "${platform}-release"
cmake --build --preset "${platform}-release" --target bg2e_player
# Example launch commands for two common architectures
case "$(uname -s)" in
  Darwin) open bin/macos_arm64_Release/Workshop.app ;;
  Linux)  ./bin/linux_x86_64_Release/Workshop ;;
esac
```

On separate machines, each checkout initially contains its own local binaries. To collect them in one working tree, copy the complete native directories back into its `sdk/platforms/`. A combined project can look like this:

```text
sdk/platforms/
  linux_x86_64_Debug/
  linux_x86_64_Release/
  macos_arm64_Debug/
  macos_arm64_Release/
  windows_x86_64_Debug/
  windows_x86_64_Release/
```

**Alternative when a compatible SDK already exists.** Transfer the complete matching directory from a trusted copy of the same SDK. For example, from the Windows project root with a matching Release unit mounted on `D:` and no existing destination unit:

```powershell
cmake -E copy_directory "D:/SDKs/windows_x86_64_Release" "sdk/platforms/windows_x86_64_Release"
cmake --preset windows-release
cmake --build --preset windows-release --target validate_sdk
cmake --build --preset windows-release --target bg2e_player
```

Avoid merging two different native directories. A library alone omits the generated ABI headers, shaders, runtime dependencies and build record. In CLion reload CMake, build **validate_sdk**, then **bg2e_player**. A compatible transferred SDK saves an engine build.

### Add Release to a Debug-only installation

Use Add platform on the **same machine** as well. Choose just Release and leave Debug and other platforms intact. Run one of these alternatives from the engine root:

```bash
./scripts/update_application_project.sh --destination "$project" \
  --mode add-platform --configuration Release
```

```powershell
.\scripts\update_application_project.ps1 -Destination $project -Mode add-platform -Configuration Release
```

Add platform replaces an existing requested unit too. It leaves common headers, host sources and other native units alone. Neither keep switch is accepted. Reload in CLion or run the corresponding Release configure and build commands above.

## 9. Update an existing project

Use Update when you intend to move the project to the engine checkout's SDK, including a new engine build or changed shared headers. It also works when release numbers have stayed the same during development. For everyday changes to a scene or plugin, use the [rebuild table](#decide-what-to-rebuild).

> **Update replaces the entire `sdk/platforms/` tree.** A Debug-only Update on Linux leaves just the Linux Debug unit, even if Windows, macOS and Linux Release were present. Back up any binaries you cannot reproduce. Use Add platform for a single missing configuration.

### Choose the scope

| Operation | Common SDK | Native directories | Composer and Player sources |
|---|---|---|---|
| Create | Initializes | Creates requested local units | Creates both and their baselines |
| Add platform | Keeps, requires matching versions | Replaces requested local units only | Keeps both |
| Update | Replaces | Replaces the entire tree with requested local units | Refreshes both unless excluded |

**Before Update.** Close both hosts, save or commit project work and keep a backup. Select the intended engine revision. Compare `apps/composer/` and `apps/player/` with their counterparts under `sdk/baseline/`. Update checks selected hosts, including added, removed and modified files. A conflict stops the update. Keep a modified host or merge the changes deliberately. Avoid editing the baseline to bypass the check.

**CLion.** Stop running configurations. Open the engine terminal, run one Update variant below and return to the application. Reload the CMake project. If the toolchain changed, select a new build directory for the profile. Rebuild **bg2e_composer** and **bg2e_player** in each installed configuration, then launch both.

**Terminal.** For an unmodified project, refresh both hosts and install Debug and Release for the local machine:

```bash
cd "$engine"
./scripts/update_application_project.sh --destination "$project" --mode update
```

```powershell
Set-Location $engine
.\scripts\update_application_project.ps1 -Destination $project -Mode update
```

If you customized Player, run this **instead** to keep its source and refresh Composer:

```bash
./scripts/update_application_project.sh --destination "$project" \
  --mode update --keep-player --vulkan-sdk "$VULKAN_SDK"
```

```powershell
.\scripts\update_application_project.ps1 -Destination $project -Mode update -KeepPlayer -VulkanSdk $env:VULKAN_SDK
```

Use `--keep-composer` or `-KeepComposer` for the opposite case. Combine both switches to retain both hosts. You are responsible for adapting retained code to new APIs. Keep switches do not preserve old native libraries.

Update refreshes the SDK, `cmake/sdk/`, notices and selected host baselines. It preserves project-owned files such as `plugin/`, `shared/`, `editor/`, `content/`, `application.json`, the top-level CMake project, presets and packaging wrappers. It does not repair deleted starter models. Review any new wrapper or top-level template changes manually when upgrading an older project.

### Rebuild and restore the other platforms

Return to Workshop with `cd "$project"` or `Set-Location $project`. For example, after a macOS Update:

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug --target validate_sdk
cmake --build --preset macos-debug --target bg2e_composer bg2e_player
cmake --preset macos-release
cmake --build --preset macos-release --target bg2e_composer bg2e_player
```

Use the equivalent preset pair on Linux or Windows. For a toolchain change, start in fresh build directories and rebuild the engine and all consumers with the same toolchain. Verify the SDK record, open the saved lamp scene, simulate, then launch Player. Check that the component values survived.

For a team, run Update once on the primary project. Transfer the updated common files and selected hosts to the other machines. On each, discard stale native units from use and run **Add platform** with the matching engine revision. Reconfigure and rebuild locally. Running full Update repeatedly on a combined checkout would remove the units you just collected.

## 10. Package the Player

Build a native distribution on each target system. Install its Release SDK first. Save the selected simulation scene under `content/scene/` with an enabled camera and all referenced resources. Check `application.json` and close both hosts.

**CLion.** Use the application project's Terminal. For a development check, select the Release profile and build **bg2e_player**. Then run the product wrapper for your OS below.

**Terminal.** The equivalent development check is `cmake --preset "$preset"` followed by `cmake --build --preset "$preset" --target bg2e_player` with `preset` set to the appropriate Release preset. The packaging script performs a separate clean Release build using CMake, stages the runtime and checks the Player. Run these commands from **Workshop**, since similarly named engine scripts package different products.

| OS | Application-root commands | Default output for Workshop 1.0.0 |
|---|---|---|
| macOS | `bash scripts/package_macos.sh` | `dist/Workshop_1.0.0_macos_arm64.zip` on Apple Silicon |
| Windows | `.\scripts\package_windows.ps1` | `dist/Workshop_1.0.0_windows_x86_64.zip` |
| Linux | `bash scripts/linux_deploy_deps.sh` once per build machine, then `bash scripts/package_appimage.sh` | `dist/Workshop_1.0.0_linux_x86_64.AppImage` on x86_64 |

Use `--destination PATH` and `--vulkan-sdk PATH` or `-Destination PATH` and `-VulkanSdk PATH` to override the output directory and SDK root. Existing artifacts are protected. Choose a new output directory or increment the product version for a new release. macOS accepts `--identity NAME` for signing. Without it, the ZIP is unsigned. Notarization is a separate step.

The distribution contains Player, its plugin, runtime libraries and physical content. Composer stays in the development project. Extract the ZIP or run the AppImage on a clean compatible machine without an adjacent SDK or source scene. Test the lamp, pause, resume and quit. Check any assets referenced through custom component fields because the dependency scanner cannot infer every plugin schema. See the [generated packaging guide](../scripts/templates/application/README.md#portable-windows-release) for platform-specific checks.

## 11. Troubleshooting

| Symptom | Action |
|---|---|
| CMake cannot find Vulkan in CLion | Set the profile cache value explicitly and reload. The terminal environment and CLion profile can differ. |
| No matching SDK | Check OS, architecture and Debug/Release. Add the missing unit or restore its complete directory. |
| Version mismatch during Add platform | Compare both version records. Match the engine checkout or coordinate a full Update. Editing version numbers by hand cannot make binaries compatible. |
| Compiler, runtime or ABI mismatch | Select the original toolchain or regenerate the SDK and rebuild every consumer. Never mix generated headers from one unit with libraries from another. |
| Component missing from Add Component | Check the plugin ID, registration, startup log and active configuration. Redeploy `deploy_plugins` with both hosts closed. |
| Player asks for a folder | Inspect the deployed `scene-config.json`, role name, relative path and matching JSON. Build `stage_scene` after configuration changes. |
| Scene import succeeds but the lamp does not respond | Copy the imported lamp's current UUID into the trigger. Check the character's First Person Controller and the overlap between Trigger layers and Detected layers. |
| Host conflict | Review the reported paths, then merge your changes or use the matching keep switch. |
| Interrupted SDK installation | Stop writers. Preserve the reported staging directory, backups and transaction journal. Follow [recovery instructions](../scripts/APPLICATION_SDK.md#interrupted-maintenance) before retrying. |

The Create and maintenance front ends return `0` on success. Failures use `2` for arguments, `3` for inputs or layout, `4` for version mismatch, `5` for host conflicts, `6` for build or staging errors, `7` for publication failure and `8` for incomplete recovery. Read the first diagnostic in the log. The [script reference](../scripts/APPLICATION_SDK.md) covers maintenance and distribution in more detail.
