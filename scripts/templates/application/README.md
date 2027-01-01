# Native application development

Open the project root in CLion or Visual Studio Code with CMake Tools.
Install CMake 3.23+, a C++20 toolchain, Vulkan SDK, GLM and SDL2.

In CLion on macOS, use Xcode or Ninja and set VULKAN_SDK in your profile
if the IDE does not inherit it. Give each generator its own build directory.
For Ninja, select Debug or Release in the CLion profile. Use Xcode for
native file dialogs. Packaging scripts use Ninja. No preset is required. Xcode and
Visual Studio expose the installed Debug and Release SDK configurations.
Select the configuration in the IDE at build time. Reload CMake after adding
a configuration. Ninja requires CMAKE_BUILD_TYPE set to Debug or Release.

For an optional preset workflow, use linux-debug (Ninja),
macos-debug (Xcode), macos-ninja-debug (Ninja) or windows-debug (Visual Studio 17 2022 x64).
Replace debug with release for Release. For example, on macOS run

```sh
cmake --preset macos-debug -DVULKAN_SDK="/path/to/macOS"
cmake --build --preset macos-debug --target bg2e_composer
cmake --build --preset macos-debug --target bg2e_player
```

Set VULKAN_SDK in the IDE cache if the IDE does not inherit your environment.
Keep local overrides in CMakeUserPresets.json. Each preset has its own build
tree. Executables appear in bin/<os>_<architecture>_<configuration>/.
The Player executable name comes from application.json. Keep its ID stable.

## Authoring

Composer opens content/scene/default/default.json for editing. Player starts
the same scene in simulation with a first-person camera. The starter scene
has sunlight, a 50 by 50 floor and a red dynamic cube. Changes saved in
Composer are visible the next time Player starts.

Use content/assets and content/shaders for application resources.

The shared module in `plugin/src/ApplicationPlugin.cpp` registers Axis Rotate. Add component
files under `plugin/src` and register their types in `registerComponents`.
Use `registerEditableComponent` for reflected properties that support undo.
Implement cloning and scene serialization in the component. Keep runtime
actions in simulation callbacks so editing a setting never triggers gameplay.
Use shared/ for headers consumed by Composer and the module. Place editor-only
code under editor/. To replace the default registration hook, implement
registerProjectTools in editor/RegisterProjectTools.cpp using ProjectTools.hpp.
Close both hosts before rebuilding. Build deploy_plugins to update both
module copies, then restart. Rebuild affected hosts after shared header edits.

## Launch and node references

Launch bg2e_composer and the product in the same output directory
(.app on macOS, .exe on Windows). See [Working content and identity](#working-content-and-identity)
to select different startup scenes. Composer simulates the open document,
including unsaved edits. Player reads the saved scene at startup.

Node UUIDs persist when opening a scene and in its isolated simulation copy.
Importing a scene or duplicating a branch assigns fresh UUIDs to all inserted
nodes. Component properties that store IDs as strings keep their old values.
They can point to the original object or fail to resolve. Select the intended
node, use **Copy ID** in the inspector and paste the UUID into the relevant
component field. Save and test both hosts.

## Agent guidance

[AGENTS.md](AGENTS.md) maps application tasks to source directories.
[CLAUDE.md](CLAUDE.md) imports the same instructions. Both files are yours
to customize. Update adds missing files and leaves existing ones untouched.

For tutorials and API references, open `doc/index.md` in the engine checkout
matching this project's SDK. Coding agents can use the [local reference](sdk/doc/index.md)
and two skills under both `.agents/skills/` and `.claude/skills/`.
Use `bg2e-sdk-component` for general scene components and `bg2e-sdk-ui-component`
for 3D displays and interactive panels. For example, ask your agent to create a
pump panel with a running indicator, a power slider from 0 to 100 and a start/stop button.

Update replaces both SDK skills in each client and `sdk/doc/`. Store your
own skills alongside them and project documentation outside `sdk/`.

## Maintenance

Keep a backup before Update. The engine scripts accept `--keep-composer`
and `--keep-player` on Unix or `-KeepComposer` and `-KeepPlayer` on
Windows. Merge changes against sdk/baseline when a selected host conflicts.
Add platform accepts neither switch. Both operations preserve content,
plugin, shared, editor, application.json and project scripts. If recovery
fails, stop writers and preserve the reported staging directory and project.
Follow Interrupted maintenance in the engine's scripts/APPLICATION_SDK.md.

## Moving the project

Keep sdk/version.json, sdk/baseline and all source files. The default
.gitignore excludes sdk/platforms, build, bin and dist. You may change it
to track binaries. No Git repository is required. After a source-only copy
restore each complete sdk/platforms/<os>_<architecture>_<configuration>
directory from a matching SDK or use Add platform from the matching engine.
All three release versions must match. Reconfigure in a fresh build tree
after moving. Update replaces all native units and refreshes both hosts by
default. Preserve customized hosts with the corresponding keep switches.

Use packaging/ for icons and product metadata and scripts/ for packaging
tools. Windows, macOS and Linux package commands are included in scripts/.

## Native runtime checks

The validate_sdk target checks the selected directory, compiler, runtime,
deployment target, versions, paired headers and native files. Each host and
the application module depend on this check. Use the same compiler version
and runtime used for the native SDK. On macOS VULKAN_SDK accepts either the
installer version folder or its macOS subfolder with SDL2 installed.

Windows and Linux share one output directory and plugins/ directory. macOS
uses Contents/lib and Contents/Resources in each bundle. Building one host
refreshes its module copy. The other macOS bundle refreshes on its next
build. Use deploy_plugins to update both without linking either host.

Engine assets, draw and bake shaders and native libraries refresh on host
builds. Hidden .bg2e-*.txt records identify managed outputs. Keep authored
files in content/. Rebuild the host after restoring a native SDK.

## Working content and identity

In Composer's Scene workspace, use **Window > Project Settings** to choose
the startup scenes for Composer and Player. **Apply** updates both
content/scene/scene-config.json and the active development configuration.
Simulation in Composer always uses the open document.

**File > Open Project Scene** lists scenes each time the submenu opens.
In Project Settings, **Add new scene** saves an empty scene with an orbit
camera, sun and environment. Use letters A-Z, a-z, digits and underscores.
Cancelling the subsequent document switch keeps the new scene on disk.
Use **Refresh** to list scenes saved elsewhere while the window is open.

You can also edit content/scene/scene-config.json directly.

```json
{
  "defaultEditScene": "default",
  "defaultSimulationScene": "default"
}
```

Save each scene as Name/Name.json with its resources. Names are folder
names. Optional searchPath is relative to the configuration file and
defaults to its directory. For example, use "levels" for levels/Name/Name.json.
Omit a key or leave its value empty to keep Composer's new document or
show Player's folder picker. The same defaults apply without a config.

A development host build writes a relative library-location.txt and, when
configured, a rebased scene-config.json beside
the executables or macOS bundles. Run the stage_scene target after manual edits
or to refresh a different build configuration.
Update and Add platform preserve the entire tree, including deletions.
For shipping, keep the selected simulation scene and its resources inside
content/scene and provide an enabled camera. Packaging copies physical
content and rewrites searchPath relative to the packaged configuration.

Put application files in content/assets and compiled .spv or .metallib
files in content/shaders. A host build refreshes assets/application and
shaders/application. Engine draw and bake shader paths remain separate.
Both hosts refuse to open scenes without the required plugin. Check the
discovery log and rebuild deploy_plugins if startup reports a missing ID.

Edit product.title, product.version and product.icon in application.json.
Use a three-part numeric version. The icon field is a basename under
packaging/. The default is player. Supply player.icns for macOS, player.ico
for Windows or player.png for Linux desktop packaging. The Linux build
places the PNG beside the executable. Keep product.id stable because it
identifies preferences and the required module. If deliberately changing
it, update the ID in plugin/src/ApplicationPlugin.cpp to match, including
the .plugin suffix. Composer retains its own identity.

## Shared library

### Try the starter assets

1. Open the Library panel in Composer. Insert the cube, sphere, plane,
   cone and cylinder from **Unit primitives**. Each placement has a
   DrawableInstance. The solids span one unit on each axis. The sphere
   radius is 0.5 and the XZ plane is 1 by 1 with zero thickness.
2. Insert **Axis rotation demo**. Expand Cube to find Sphere and Cylinder.
   Each node has a Transform, a DrawableInstance and **Axis Rotate**.
   Select X, Y or Z in the inspector. Rotation speed is signed degrees
   per second. Amplitude is the maximum offset in scene units. Frequency
   is measured in cycles per second. Zero amplitude disables travel.
3. Start simulation. The parent rotates the whole assembly while each child
   also moves along its selected axis in parent space. Stop and save.
   Inspect the scene JSON for `@library/primitives/cube`, `sphere` and
   `cylinder` under the same prefix. The prefab expands into editable nodes.
   Open the saved scene in Player to check the animation.
4. Read `plugin/src/AxisRotateComponent.cpp`. The registration function
   defines the inspector with reflection. The serializer persists settings
   while the simulation callbacks keep elapsed angles and base poses local
   to playback. Declare no file dependencies only for components whose
   serialized fields can never refer to files.

### Catalog ownership

Track `content/library/library.json` and all of `content/library/library/`,
including the empty directory placeholder. Composer edits this fixed
catalog. Player reads the saved project original. Rebuild `stage_scene`
after moving the project. Its locator also works without scene-config.json.
An absent catalog is an error. For an intentionally empty project the JSON
is `{"fileType":"vwgl::library","version":"1.2","root":[]}`.
Restore lost content from backup. Only Create seeds it.

Use **Import BG2** or **Import Prefab** in the Library workspace. A model
with ID path `parts/latch` can point to `p17/item.bg2`. Insert it into two
scenes to share geometry through `@library/parts/latch`. Each instance has
its own material edits. ID paths are case-sensitive. Review **Window >
Library Resources** and plugin code before renaming. Lookup takes the first
complete match. Different full file paths identify independent originals.
After reopening, reuse a registered path or link instead of relying on an
earlier external import.

Packaging includes the whole tree, including hidden and plugin-only models.
Keep files physical and portable. Registered plugin data is opaque to the
resource inspector. Check its dependencies separately. The packaged Player
reads `library/library.json` beside the executable or under
`Contents/Resources` on macOS. Leave packaged resources unchanged.

## Portable Windows Release

Use a Windows x64 machine with Visual Studio 2022 C++ tools, a matching
windows_x86_64_Release unit and VULKAN_SDK. Configure defaultSimulationScene
with an enabled camera. Keep its references inside that folder. Close
running hosts and run the following command from the project root.

```powershell
.\scripts\package_windows.ps1 -Destination .\dist
```

The optional -VulkanSdk parameter overrides VULKAN_SDK. The default output
is dist/<name>_<version>_windows_x86_64.zip. Existing archives are preserved.
The package is unsigned. Apply any organization-specific signing process
separately and verify the resulting archive on a clean Windows system.

The script builds the Release Player and its module in a private directory.
It copies physical scene files, engine and application resources and notices.
Only the application module goes in plugins/. Native dependencies go beside
the executable. The staging check runs the Player with --bg2e-verify-package
to load the module and validate scene dependencies and the camera without
opening a window. This executes the project's plugin code. Check custom
component resources that the engine cannot infer from their schemas.

Extract the complete folder and test startup, simulation, pause, resume and
quit with the intended graphics driver and no development SDK on PATH.
See build-info.json inside the extracted folder for product identity, engine
provenance, toolchain and Release configuration.

## Script compilation cache

Packaging reuses `build-scripts/Release` in the application project. This cache
is ignored by Git and separate from IDE builds. Pass `--clean-build` (shell) or
`-CleanBuild` (PowerShell) to regenerate it. Do not run multiple packaging scripts
simultaneously for the same project. On Windows the script temporarily maps the
project to a free drive letter with `subst` and remembers that letter for future
builds. If the letter becomes unavailable, the build cache is recreated. In an
existing project with an older Windows wrapper, pass `-CleanBuild` directly to
`cmake/sdk/PackageWindows.ps1` after updating the SDK.

## macOS Release

Install Xcode, Ninja and the Vulkan SDK with SDL2. Include the matching native
Release unit and configure defaultSimulationScene with an enabled camera and
local dependencies. From the project root, choose one of these commands.

```sh
bash scripts/package_macos.sh
bash scripts/package_macos.sh --identity "Developer ID Application: Example (TEAMID)"
```

Use --vulkan-sdk PATH to override VULKAN_SDK and --destination PATH to
select dist or an external directory. The default archive is
`dist/<name>_<version>_macos_<architecture>.zip`. Existing archives are
preserved. Packaging uses a persistent Ninja Release build targeting macOS 26.0.

The ZIP contains the Player app with its own Contents/scene, Contents/lib
and Contents/Resources/plugins. Without --identity the distribution is
unsigned. With --identity the script signs the libraries and plugin before
the bundle and verifies signatures before and after extraction. A signing
failure stops publication. Notarization is separate.

The extracted Player runs --bg2e-verify-package, which executes your plugin
and checks scene dependencies and the camera. Test the extracted app on a
Mac without the SDK or an adjacent scene folder. Verify startup, playback,
plugin behavior and native dialogs. For signed builds also run
`codesign --verify --deep --strict --verbose=2 YourProduct.app`.

## Linux AppImage

Build the SDK Release unit and Player on the oldest Linux system you
intend to support. Ubuntu 24.04 LTS is a suggested initial build baseline
for testing. Compatibility depends on the actual compiler, glibc and C++
runtime used by both builds. A newer build host can raise the minimum.

Install the build dependencies including CMake, Ninja, GTK 3, SDL2 and the
Vulkan SDK, plus Bash, GNU coreutils, curl, patchelf and ldd. Use the same
architecture as your target (x86_64 or arm64). Configure defaultSimulationScene
with an enabled camera and keep referenced files inside the scene tree.
Run these commands from the generated project root.

```sh
bash scripts/linux_deploy_deps.sh
bash scripts/package_appimage.sh
```

The first command downloads and checks the pinned linuxdeploy and GTK
plugin once per build machine. The second uses VULKAN_SDK by default.
Override it with --vulkan-sdk PATH. Use --destination PATH for an external
directory. The default output is `dist/<name>_<version>_linux_<architecture>.AppImage`.
Existing images are preserved. Supply a square PNG in packaging/ using
the configured icon basename. The SDK material editor icon is the fallback.

Packaging runs the extracted Player and AppRun with --bg2e-verify-package
and executes the application plugin. Check the printed library paths for
unexpected build-host dependencies. The Player locates resources relative
to /proc/self/exe. It reads usr/scene-config.json, usr/scene, usr/bin/library, usr/bin/assets and
usr/bin/shaders inside the image. Keep writable preferences in user storage.

Test on a clean compatible system with a working Vulkan driver and FUSE
for mounting. Make the downloaded image executable with chmod +x. Launch
it from another directory without adjacent content. Also run the image with
--appimage-extract in an empty folder and launch ./squashfs-root/AppRun.
Check the scene, plugin, physics, persistent preferences and native dialog
fallback in both X11 and Wayland sessions.
