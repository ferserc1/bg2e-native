# Build a scene player with bg2 engine

For an independent project, follow [Create](../../../scripts/APPLICATION_SDK.md)
and build `bg2e_player` using the [native presets](../../../scripts/templates/application/README.md).
Launch the product named in `application.json` from
`bin/<os>_<architecture>_<configuration>/`. Choose the startup scenes in
[Composer's Project Settings](../../apps/draw_composer.md#project-scenes-in-sdk-composer).
Run `stage_scene` after manual configuration edits. Reload a saved scene
or restart Player to see content changes. Packaging from the application
root collects the scene tree, shared library, module and runtime into `dist/`.

By the end of this tutorial you will have a maximized desktop window that opens
a saved scene, starts its simulation immediately and lets you pause and resume
playback. You will also know where to change the startup scene, camera,
controls and window for your own application.

You need no previous bg2 engine experience. The code uses C++20. If you only
want to play a scene, follow steps 1–4. To build your own version, continue
through the source walkthrough in steps 5–10. Step 11 gives you a small
customization exercise and step 12 helps you check the result.

The [complete application](../../../apps/bg2e_player/) is already in this
checkout. All paths below start at the repository root unless stated otherwise.
The code excerpts explain particular decisions. Follow the links to the full
files for the includes, declarations, error paths and license headers.

## 1. Understand what the player runs

A **scene** describes a world. Its **nodes** form a tree. For example, a camera
mounted on a player moves with its parent. A **component** gives a node a job.
A transform places it, a drawable makes geometry visible, a camera supplies a
view and a rigid body lets physics change its motion.

**Composer** is the application in which you author and save these nodes.
**Player** loads that saved document into memory and runs it. It has no editor
toolbar or stop button. Quitting discards the in-memory simulation. Relaunching
starts from the saved poses.

Three independent pieces cooperate during playback.

| Piece | Job |
|---|---|
| Application loop | Own the window, process operating system events and request frames. |
| Simulation delegate | Route input to the scene and advance its components and Jolt physics worlds. |
| Renderer | Draw the current scene from the active camera. |

A **delegate** is an object the engine calls at particular times. You supply
these objects once, then let the engine drive them. A scene can have a camera
and no player at all. For example, a fixed camera can watch a cube fall.

## 2. Get the code and build the two applications

Install Git, CMake 3.23 or later, a C++20 compiler and the Vulkan SDK. You need
a working graphics driver. The repository uses the SDK during configuration
even when the selected renderer backend is Metal.

- On Linux install Ninja, SDL2, GTK3 and GLM development packages. On Debian
  systems the usual starting packages include `build-essential`, `ninja-build`,
  `libsdl2-dev`, `libgtk-3-dev` and `libglm-dev`.
- On macOS use full Xcode with the Metal tools, macOS 26 or newer, and the
  SDK components for SDL2, GLM and VMA. Use the Xcode generator for the
  native folder picker.
- On Windows use Visual Studio 2022 with Desktop development with C++,
  the x64 toolchain and the SDK components for SDL2, GLM and VMA.

See the [repository setup](../../../README.md) and
[build notes](../../architecture/build_and_distribution.md) for dependencies.
If you already have this checkout, open a terminal in its root. Otherwise run

```sh
git clone https://github.com/ferserc1/bg2e-native.git
cd bg2e-native
```

Replace the example SDK path with your installation directory. The first
command configures a build tree in `build-player`. The second builds the
player and the editor used to create the sample scene. If you already have a
saved scene, omit `bg2e_composer` from the build command. Use a fresh build
directory when changing generators.

### Linux

```sh
cmake -S . -B build-player -G Ninja -DCMAKE_BUILD_TYPE=Debug -DVULKAN_SDK=/path/to/sdk
cmake --build build-player --target bg2e_player bg2e_composer
./bin/linux/bg2e_composer
```

### macOS

```sh
cmake -S . -B build-player -G Xcode -DVULKAN_SDK=/path/to/sdk
cmake --build build-player --config Debug --target bg2e_player bg2e_composer
open bin/macos/Debug/bg2e_composer.app
```

### Windows PowerShell

```powershell
cmake -S . -B build-player -G "Visual Studio 17 2022" -A x64 -DVULKAN_SDK="C:/VulkanSDK/your-version"
cmake --build build-player --config Debug --target bg2e_player bg2e_composer
& .\bin\windows\Debug\bg2e_composer.exe
```

The commands use the default output directories. If you set `PRODUCT_DIR`,
look in your chosen output directory. Keep the engine library, shaders and
assets with the application. On macOS keep the entire application bundle.

## 3. Make a scene with an observable result

Use a new folder for this exercise so that you keep your original work safe.
If you already have a working Composer scene with an enabled camera, skip
to step 4.

1. In Composer choose **File > New Scene**. Keep the initial camera.
2. Choose **Create Node > Physics Domain**. Name the node **Room**. A domain
   defines a physics world for its descendants. Leave its transform at the
   identity and its gravity at (0, −9.8, 0). Y points up.
3. Choose **Create Node > Volume**. Use the initial cube to
   make a floor 10 units wide, 1 unit tall and 10 units deep. Use **Center
   All**, select **Drawable + Collider** and **Triangle mesh (static)**,
   then **Apply**. The drawable provides the visible surface. The collider
   provides the shape that other objects can touch.
4. Composer publishes new volumes under the document root. Drag the floor
   onto Room. Set its position to (0, −0.5, 0). Its top now lies at Y = 0.
5. Make a second volume. Use a centered unit cube, **Drawable +
   Collider** and **Convex hull**. Apply it, drag the cube onto Room,
   set its position to (0, 3, 0)
   and add a **Rigid Body** component in **Dynamic** mode. A moving body
   needs a supported moving shape. The static triangle mesh used for the
   floor would fail here.
6. Frame both objects in the camera view. Choose **Window > Workspace >
   Simulation**. The cube should drop onto the floor and settle with its
   center near Y = 0.5. Press **Escape** in Composer to return to the
   original pose. If that fails, check the hierarchy, colliders and camera
   before proceeding. The [Composer simulation notes](../../apps/composer/simulation.md)
   cover additional setups.
7. Choose **File > Save As...**. In a new location save the scene with the
   name **Workshop**. Inspect the result in your file manager. Find the
   folder named `Workshop` containing `Workshop.json`. Keep every generated
   model, texture and other resource in its original relative location.

A scene folder follows the convention `Name/Name.json`. The JSON describes
the tree and can reference other files. Copying only the JSON can leave the
scene without geometry. A prefab intended for import may also lack a camera.

## 4. Play the scene and set up automatic launch

For this manual selection exercise, omit `defaultSimulationScene` from
`scene-config.json` or leave the name empty. In a generated project, build
`stage_scene` after changing the source configuration. Run the command for
your system.

| Platform | Command |
|---|---|
| Linux | `./bin/linux/bg2e_player` |
| macOS | `open bin/macos/Debug/bg2e_player.app` |
| Windows PowerShell | `& .\bin\windows\Debug\bg2e_player.exe` |

Select the **Workshop directory** in the dialog. For example, given
`Documents/Workshop/Workshop.json`, choose `Workshop`. Choosing Documents
would make the loader look for `Documents/Documents.json`.

The window shows a progress bar while the scene loads. Watch the cube fall
when playback begins. Press **Escape** during the fall. The last scene
image stays on screen and the **Paused** dialog offers three choices.

| Button | Result |
|---|---|
| Resume | Close both windows and continue from the frozen pose. |
| Graphics Settings | Open the graphics window while keeping the pause dialog open. Closing just the settings leaves the simulation paused. |
| Quit | Exit the application through its normal shutdown path. |

Try the **Low** preset if available. Close the graphics window, choose
**Resume**, then compare the scene frame rate in the title bar with the
same camera view. The paused image cannot preview changes. Available
controls depend on the graphics backend and device. The player remembers
graphics preferences independently of Composer.

During playback you can also quit with **Command+Q** on macOS, **Alt+F4**
on Windows or Linux, or the window close control. Open the same folder
again to see the drop repeat.

For automatic launch, place `scene-config.json` and the complete `Workshop/`
directory containing `Workshop.json` beside the executable or macOS bundle.
In a generated SDK project, put them in `content/scene/` and run `stage_scene`.

```json
{
  "defaultEditScene": "Workshop",
  "defaultSimulationScene": "Workshop"
}
```

Use a relative `searchPath` if the scene folders are somewhere else. For
example, set it to "scene" to load scene/Workshop/Workshop.json. The
[Scene API](../../api/scene/Scene.md#startup-scenes) lists the search order.
For a signed macOS app stage the configuration and scene tree in Contents
before signing. For AppImage put them in usr, one level above usr/bin.
The downloaded image's containing folder is outside this search.

Launch again. The folder picker should disappear and the cube should fall
immediately. Starting from a different working directory gives the same
result. The first configuration found wins, even when it omits the Player
key. A missing configured document or malformed JSON produces a diagnostic
and manual selection. Player does not try a second configuration.

## 5. Set up a target of your own

The following steps explain the finished implementation. To follow along
without changing the original, copy the entire [bg2e_player directory](../../../apps/bg2e_player/)
to `apps/my_player`. Edit the copy. If you prefer to type the code yourself,
create this layout and use each linked source file as the complete listing.

```text
apps/my_player/
├── CMakeLists.txt
└── src/
    ├── Application.hpp
    ├── Application.cpp
    ├── AppDelegate.hpp
    ├── AppDelegate.cpp
    └── main.cpp
```

1. In the copied [CMakeLists.txt](../../../apps/bg2e_player/CMakeLists.txt)
   set `APP_TARGET_NAME` to `my_player`. Give the Apple bundle its own
   reverse-domain identifier, for example `org.example.my-player`, and
   change its display name to `My Player`.
2. Add `add_subdirectory(my_player)` once to [apps/CMakeLists.txt](../../../apps/CMakeLists.txt).
   Keep the original target registration intact. The targets are separate
   executables, so they can initially share the same C++ namespace.
3. Keep the call to `bundle_app_sdl(TARGET_NAME ${APP_TARGET_NAME})`.
   The [shared CMake helper](../../../cmake/utils.cmake) creates the executable,
   finds the top-level source files under `src`, links SDL and the engine,
   and deploys standard resources. Keep the SDL include directories too.
4. Configure from the repository root again after adding new files. The
   top-level build supplies the helper, C++20 settings and dependencies.
   The subdirectory alone lacks that setup.

## 6. Start the window and choose an application identity

Open [main.cpp](../../../apps/bg2e_player/src/main.cpp). The core startup
sequence for your copy can be written as follows inside the existing try block.

```cpp
bg2e::app::MainLoop loop("org.example.my-player");
bg2e_player::Application application;
application.init(argc, argv);
loop.initWindowConfig(bg2e::app::WindowConfig::maximized("My Player"));
return loop.run(&application, bg2e::draw::EngineConfig{});
```

Create one loop first. It supplies the current application identity for
preferences and the shortcut dispatcher. Use the same ID as your bundle.
The application object lives until `run` finishes. The default engine
configuration chooses Metal on macOS and Vulkan on Windows and Linux.

This one-argument constructor selects `ApplicationMode::Standalone`.
The generated SDK project supplies `APPLICATION_ID` and selects `SdkPlayer`
for development or `PackagedPlayer` for distribution. Both open a read-only
catalog and support switching project scenes during playback. Keep the
generated mode selection and package verification when customizing those hosts.

The loader handles cancellation and recoverable scene errors inside the loop.
If an exception reaches `main`, the outer handler reports it on standard
error and in a message box, then returns a failure code.

## 7. Connect rendering, simulation and input

Open [Application.hpp](../../../apps/bg2e_player/src/Application.hpp) and
[Application.cpp](../../../apps/bg2e_player/src/Application.cpp). The header
declares a subclass of `bg2e::app::Application`. Its `init` method connects
the objects the windowed loop requires.

```cpp
auto simulation = std::make_shared<PlayerSimulation>();
auto delegate = std::make_shared<AppDelegate>(simulation);
auto ui = std::make_shared<PlayerUI>(delegate, simulation);
setSimulationDelegate(simulation);
setRenderDelegate(delegate);
setUiDelegate(ui);
```

1. Create a simulation delegate. A C++ shared pointer lets the application,
   the render delegate and the UI refer to the same simulation.
2. Pass it to the render delegate so the loader can start playback. Pass
   both objects to the UI so it can bind graphics preferences and route input.
3. Register the simulation. Without a separate input delegate, the application
   uses it for keyboard, mouse and focus events. The render loop also
   advances it automatically.
4. Register the render and UI delegates. The windowed loop requires both.
   The UI draws the settings window only when it is open.

### Connect graphics settings before the first frame

In the PlayerUI constructor, obtain the preferences scope
`draw.bg2e_player.graphics`. Create a `RenderSettingsPreferences` object,
enable automatic persistence and exclude scene settings from automatic
persistence. Call `connect(delegate)` before the renderer attaches and
`_graphics.bind(preferences)` to give the window access to the settings.
The window retains the preferences object. Its renderer callbacks rebuild
the available controls on attachment and restore saved preferences on first use.
Choose a unique preferences scope for your own application.

### Pause the simulation while keeping the UI responsive

1. Register Escape through `MainLoop::shortcuts()`. The handler locks a
   weak pointer to the UI and calls `PlayerUI::pause()`. Check that playback
   is running and that another operation has not already paused the scene.
2. Call `MainLoop::pauseScene()`. The [draw loop](../../../lib/src/bg2e/draw/RenderLoop.cpp)
   skips the scene refresh, including the registered simulation update.
   It also clears the accumulated scene time. The physics worlds remain
   alive, so resuming after a long pause does not replay the elapsed time.
3. Separately call `setInputPaused(true)` on the player's simulation subclass.
   This clears held input through `focusLost()`, remembers whether the mouse
   was captured and blocks gameplay events during the transition.
4. Open a [ModalDialog](../../api/ui/Modal_and_JSON_Editor.md#modaldialog).
   Defer its first draw by one UI frame so a quick Escape tap cannot also
   dismiss it. The loop continues to present the UI over the retained scene.
   If a resize replaces the scene image, the clear color is used until resume.
5. Draw the three buttons inside the modal callback. Draw the graphics
   window **inside that same callback** so it belongs to the modal's input
   hierarchy. Its close button dismisses only the graphics window.
6. On Resume or dismissal of the pause dialog, close the graphics window,
   restore gameplay input and previous mouse capture, then call
   `MainLoop::resumeScene()`. This requests a fresh scene image. Quit calls
   `MainLoop::exit()` and lets the loop clean up the simulation.

The [scene pause API](../../api/app/MainLoop.md) controls updates driven
by this loop. If your application advances physics manually on another
thread, it must also suspend that work.

The macOS shortcut uses `cmdOrCtrlModifier` and `KeyQ` inside the macOS
branch. Registering it everywhere would also bind Control+Q on other
systems. Windows and Linux use their native Alt+F4 window-close handling.
The player leaves the simulation's local stop and release shortcuts empty.
Scene components can still use keyboard and mouse input.

## 8. Choose a renderer and locate the scene

Read [AppDelegate.hpp](../../../apps/bg2e_player/src/AppDelegate.hpp) and
[AppDelegate.cpp](../../../apps/bg2e_player/src/AppDelegate.cpp).
`DefaultRenderLoopDelegate` manages renderer initialization, resizing,
drawing and shutdown. Its constructor takes exclusive ownership of a
`RendererDeferred` through a C++ unique pointer. The player calls
`setContinuousRendering(true)` so another scene frame is requested after
each update, including when nobody is touching the keyboard.

Override `initScene()` and call the inherited initialization first. The
engine has assigned `_engine` and initialized the window UI. Call
`beginLoad({})` to schedule `MainLoop::runExclusiveOperation` with an opening message, a step callback
and a completion handler. The main loop presents a loader frame before
executing the first step. It continues processing window events and pauses
scene rendering while the operation owns the UI.

The step captures a shared `SceneLoad` object that survives between frames.
On its first step it obtains the configured folder once.

```cpp
const auto folder = bg2e::scene::Scene::defaultSimulationScenePath();
if (!folder.empty())
{
    load->documentPath = bg2e::db::resolveSceneLoadPath(folder);
}
```

Composer uses `Scene::defaultEditScenePath()` to open its startup document.
**Simulate** in Composer runs a copy of the active document, even if the two
roles name different scenes. To compare playback against the editor, set
both roles to the same folder and save your changes before restarting Player.

If `documentPath` is empty, the loader calls `FileDialog().pickFolder()`.
It resolves the selected folder to a JSON file. On cancellation it calls
`MainLoop::current()->exit()` and returns `OperationStep::PollGpu` so the
loop can shut down cleanly.

## 9. Load in stages and preserve the camera

A synchronous call to `db::loadScene(file, engine)` would keep the main
thread busy until all resources were ready. To let the progress bar repaint,
split the work between `SceneLoad::read` and `SceneLoad::advance`.

1. Once [resolveSceneLoadPath](../../../lib/include/bg2e/db/scene_path.hpp)
   supplies the document path, `read` starts `std::async(std::launch::async, ...)` with a copy of it.
   The worker only calls [readSceneDocument](../../../lib/include/bg2e/db/scene.hpp).
   Its future owns the result and joins the worker on shutdown.
2. Poll the future with a zero timeout. Return control to the main loop
   while waiting. The step returns `OperationStep::Present` so the window
   can redraw between checks.
3. When the future is ready, `read` stores the parsed JSON in `schema`.
   On the main thread, `advance` calls `Scene::deserialize` with the schema,
   `documentPath.parent_path()` for relative resources and
   `bg2e::db::LibraryResolver::forDocument(documentPath)` for linked models.
   `configuredMainCamera()` finds the saved enabled camera or falls back to
   the first enabled camera. It throws if none exists. Also check that the
   camera has a projection for mapping the world onto the screen.
4. Assign a drawable cache to the root, prepare the scene's fonts, then
   collect each node's ordered components and visit its children. The font
   pass makes declarations available before text components need them.
5. Call each component's `loadResources` on the graphics thread. Check the
   clock after each component and yield after roughly eight milliseconds.
   This groups cheap work without introducing one frame of delay per node.
   The bar measures completed components. A single upload can take longer
   than the budget, so this fraction cannot predict time remaining.
6. On a startup load or camera error, show the diagnostic, release the candidate,
   clear the path and reset the counter. The next step offers a new folder.
   On success, present the startup message before starting physics.

The step callback records the document identity with `ProjectSceneHost::setDocument`
and binds a scene request callback using weak references to the delegate
and scene. These are host integration details. It then connects physics and drawing.

```cpp
_playback->start(load->scene);
setScene(load->scene->rootNode()->shared_from_this());
```

The first call keeps the full scene alive, initializes the physics domains
and activates the selected player.
The second call queues the existing root for the renderer. Sharing the
existing node preserves ownership and its connection to the runtime camera.

The player defers the base `prepareFrame()` until playback starts. This lets
the loader appear before expensive renderer initialization and makes the
real scene the first target for graphics preferences. The next operation
step returns `Complete`, which removes the loader and resumes drawing.
See the [exclusive operation lifecycle](../../architecture/composer_blocking_operations.md)
for the boundary between CPU parsing and graphics work.

The [scene format](../../api/db/DrawableSceneFormat.md#node-ids-and-scene-selections)
stores `mainCamera` and `mainPlayer` by node ID. If the file omits
`mainPlayer`, a sole enabled player can become active automatically.
An explicit null means start without a player. A first-person player can
supply an eye camera. Without a usable player camera the configured view
remains available.

### Switch scenes in the SDK Player

Create a second project scene called `Workshop_02` in SDK Composer.
Keep the original scene as **Player scene**. In a component on that scene,
handle a one-time event such as entering a doorway on the main thread.
Use a folder name from `bg2e::scene::Scene::projectScenes()`. For example,
this helper returns the request status to the event handler.

```cpp
bg2e::scene::SceneOpenResult enterWorkshop(bg2e::scene::Scene& current)
{
    return current.openProjectScene("Workshop_02");
}
```

Check the [request result](../../api/scene/Scene.md#project-scenes).
`Accepted` means the request is queued. A second request while it is
pending returns `Busy`. Avoid repeating the request on every update.
Requesting the current name reloads it from disk. Standalone Player and
Composer simulation return `NotSupported`.

1. `requestScene` schedules a safe update between frames. It rechecks the
   originating scene and target file before calling `beginLoad(file)`.
2. The loader reads the new document and runs `validateSceneForPlayback`
   while the old scene is still attached. A read or validation failure
   leaves the current simulation intact.
3. After validation, `unloadScene` stops playback, replaces the deferred
   renderer with its settings preserved, detaches the old graph and releases
   its GPU resources and drawable cache. Release component-owned references
   in stop callbacks. Resolve targets again in the new scene.
4. The loader prepares the new graph as above. If loading fails after
   detachment, Player tries the previous document once if it differs from
   the target. That restores saved content and loses runtime changes.
   Without a successful recovery, Player offers the folder picker.

Verify that `projectSceneName()` returns `Workshop_02` in the new scene.
Restart Player and check that the original startup scene still opens.

### Node targets during playback

Player restores the node IDs saved in the selected document. A trigger can
store a target UUID and resolve it from its own scene root. The same UUID
identifies the corresponding object in Composer’s isolated simulation.
Resolve the target separately in each tree. If a trigger fires but nothing
moves, check whether you imported or duplicated the scene. The new nodes
have fresh UUIDs and the component may still contain the original value.
[Copy the new ID and update the target in Composer](../../apps/draw_composer.md#node-ids-and-imported-references).

## 10. Follow one frame and shutdown

Trace the sequence in the [draw loop](../../../lib/src/bg2e/draw/RenderLoop.cpp).

1. The application processes window events. Input reaches the registered
   simulation delegate, which forwards it through the scene graph.
2. On a refreshed scene frame, the draw loop calls the registered
   simulation's `update` with elapsed scene time **in seconds**.
3. The render delegate updates the renderer using the resulting poses.
   Continuous rendering requests another frame.
4. The renderer records the draw commands and the window presents the image.
5. On shutdown the loop stops the registered simulation before delegate
   cleanup. Components receive their stop callbacks, cursor capture ends
   and physics resources are released.

There is no second physics loop to write. Calling `_playback->update()`
again inside a custom render update would advance time twice. If you add
an update override for your own work, call the inherited render update
once so rendering and frame requests continue. The
[physics API](../../api/physics/index.md#scene-simulation) also describes
manual stepping for programs outside this registered loop.

## 11. Customize your copy

Try these changes one at a time so you can see which one changed playback.

### Give the application its own scene

Set `defaultSimulationScene` in `scene-config.json` and supply the
matching `Name/Name.json` folder. Set `defaultEditScene` independently to
open a different document in Composer. In SDK Composer, choose both scenes
in **Window > Project Settings** and click **Apply**. If you edit the file
under `content/scene` manually, build `stage_scene` before restarting.

### Choose a fixed window size

In main.cpp replace the maximized configuration with

```cpp
loop.initWindowConfig(bg2e::app::WindowConfig::withSize("My Player", 1280, 720));
```

Reconfigure with the command from step 2. On Linux run
`cmake --build build-player --target my_player`. On macOS or Windows run
`cmake --build build-player --config Debug --target my_player`. Launch
`my_player` from the same directory as the original. Check the title,
window size and startup folder.

### Change from an observer to a playable character

1. Reopen Workshop in Composer. Select Room and choose **Create Node >
   Player**. Position the character above the floor, away from the falling
   cube. Keep the camera child under the player.
2. In the Scene inspector set that controller node as the main player.
   Save the scene and refresh the complete copy beside your application.
3. Launch again. Use the mouse to look around, W/A/S/D to walk and Space
   to jump with the default first-person settings. Switch to another window,
   return and left-click to resume a suspended capture.
4. To return to a fixed view, choose **Start without a player** in Composer,
   set the desired main camera and save again.

See [first-person setup](../../apps/composer/simulation.md#walk-and-jump)
for collider dimensions and control settings. These controls belong to
the saved components. The same executable can run either version.

## 12. Verify the behavior

Use disposable copies for failure tests. Keep your original scene intact.

| Test | Expected result |
|---|---|
| Omit the Player key, then cancel | The folder picker appears and the program exits cleanly. |
| Choose an empty directory, then Workshop | An error appears, the picker reopens and the valid scene runs. |
| Select a folder without its matching JSON file | Player reports the missing document and offers the picker. |
| Place two configurations in the search path and omit the Player key in the first | The picker opens even if the second file selects a valid scene. |
| Choose different edit and simulation names | Composer opens the edit scene. Player opens the simulation scene. |
| Put malformed JSON in the first configuration | Player reports an error and offers the picker. |
| Open a scene without an enabled camera | The camera diagnostic appears and selection resumes. |
| Open a large scene | The loader appears before scene loading and advances as components finish. |
| Press Escape while the cube falls and wait five seconds | The pause menu appears and the cube stays frozen. Resume continues the fall without jumping ahead. |
| Choose Graphics Settings, edit a setting and close just that window | The pause dialog remains usable. Resume shows the updated scene. |
| Choose Quit while paused | The application exits without another simulation step. |
| Pause while walking, release the movement key and choose Resume | The pointer is available while paused. Capture resumes without a stuck movement key. |
| Change a graphics preference and relaunch | The player restores the saved graphics preference. |
| Close and reopen the same scene | The cube starts from its authored height again. |
| Use the system quit shortcut while the mouse is captured | The window closes and capture ends. |

If the picker appears unexpectedly, locate the first deployed
`scene-config.json` in [search order](../../api/scene/Scene.md#lookup-order).
Check `searchPath`, then match `defaultSimulationScene` to both the
directory name and the JSON stem. On macOS check the bundle's actual
`Contents` directory and the generator used to build the app. If the scene
loads but objects are missing, compare the copied resource tree with the
original save. If the view is unexpected, inspect both the main camera
and the main player before changing renderer code.

For a separate project using prebuilt engine libraries, continue with the
[standalone project instructions](../../architecture/build_and_distribution.md#distribution-and-external-applications).
