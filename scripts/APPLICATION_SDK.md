# Application SDK — combined development trial

Follow [Build Workshop](../doc/sdk_quickstart_part_1.md) for a guided setup,
[Launch and remove a ball](../doc/sdk_quickstart_part_2.md) for plugin development
and [Share models and prefabs](../doc/sdk_quickstart_part_3.md) for the SDK library.

Run the following commands from the engine root. Use a new project outside
the engine tree, with an existing parent directory. Close Composer and
Player before each build or SDK change. Each invocation incrementally builds the native engine using the shared
`build-scripts/Debug`, `build-scripts/Release` and `build-scripts/shaders`
caches in the engine checkout. Omit the configuration to build both Debug and
Release. Pass `--clean-build` or `-CleanBuild` to rebuild the selected native
configurations and shared shader cache from scratch. Do not run multiple build
scripts simultaneously in the same checkout. Windows uses a dynamically
assigned `subst` drive to shorten build paths. See [Packaging](PACKAGING.md).

The trial below starts with Debug, updates Debug and adds Release on the
same machine. To add another OS, repeat Add platform on that OS using its
native toolchain. All three commands require CMake 3.23+, a C++20 compiler,
Vulkan SDK, SDL2 and the normal engine build dependencies. The scripts use Ninja on macOS and Linux, and Visual Studio 17 2022 x64 on Windows.
The generated macOS project also supports Ninja for development in CLion.
Use separate build trees for Xcode and Ninja. Both use the same exported SDK.
Use Xcode when testing native file dialogs. The macOS packaging scripts use Ninja and sign staged bundles with codesign.

## macOS and Linux

Set VULKAN_SDK in your shell or supply `--vulkan-sdk PATH` on each command.
macOS accepts the SDK version directory or its macOS subfolder. Install the
SDL2 component with the Vulkan SDK.

```bash
project="$HOME/Orbit Demo"
./scripts/create_application_project.sh --destination "$project" \
    --name Orbit --id org.example.orbit --configuration Debug

./scripts/update_application_project.sh --destination "$project" \
    --mode update --configuration Debug

./scripts/update_application_project.sh --destination "$project" \
    --mode add-platform --configuration Release
```

## Windows PowerShell

Set `$env:VULKAN_SDK` or append `-VulkanSdk PATH`.

```powershell
$project = Join-Path $HOME 'Orbit Demo'
.\scripts\create_application_project.ps1 -Destination $project -Name Orbit -Id org.example.orbit -Configuration Debug
.\scripts\update_application_project.ps1 -Destination $project -Mode update -Configuration Debug
.\scripts\update_application_project.ps1 -Destination $project -Mode add-platform -Configuration Release
```

## Startup scenes

Create copies scripts/templates/application/content/scene into the new
project once. To customize future projects edit this template, including
default/default.json and its models. Maintenance never seeds or repairs
content. For an older project, refresh both hosts and the native SDK,
then create content/scene/scene-config.json manually. Set defaultEditScene
and defaultSimulationScene to the desired folder names. For an existing
content/scene/start/start.json use "start" for both. Optional searchPath
is relative to the configuration file. See the [Scene API](../doc/api/scene/Scene.md#startup-scenes).

In the SDK Composer Scene workspace, open **Window > Project Settings**,
choose **Editor scene** and **Player scene**, then click **Apply**.
Composer updates the source file and the current development configuration,
preserving their respective search paths. Run `stage_scene` after manual
configuration edits or to refresh a different build configuration.
Packaging reads the source file and generates a new relative path for the package.

Use **File > Open Project Scene** to open an existing scene.
**Add new scene** saves a camera and sun with an environment before asking
to replace the current document. Cancelling leaves the new scene on disk.
Creating or opening a scene leaves the startup selections unchanged.
Composer’s Simulation uses the current document, including unsaved edits.

In the Player, pass a name from `bg2e::scene::Scene::projectScenes()` to
`scene()->openProjectScene(name)` from an active component. Check the
[request result](../doc/api/scene/Scene.md#project-scenes) and use
`scene()->projectSceneName()` to identify the current scene. Composer
returns `NotSupported` for opening, including during simulation.

## Agent guidance and local documentation

For tutorials and API references, start with the [engine documentation](../doc/index.md)
in the engine checkout matching your SDK version. The copy in `sdk/doc/`
primarily gives coding agents local context when working in the application
project. Some examples and source links refer to files in the engine checkout.

Create and Update install the complete engine `doc/` tree in `sdk/doc/`
and two skills under both `.agents/skills/` and `.claude/skills/`.

- [bg2e-sdk-component](templates/application-skills/bg2e-sdk-component/SKILL.md) covers general plugin components.
- [bg2e-sdk-ui-component](templates/application-skills/bg2e-sdk-ui-component/SKILL.md) covers in-world UI components, widget layout, registration and simulation input. Its SDK documentation links resolve in the generated project.

Update replaces the SDK documentation and both skill directories for each
client, including local edits. Keep application documentation outside
`sdk/` and custom skills in sibling directories. Client settings and other
skills are preserved.

Create provides root `AGENTS.md` and `CLAUDE.md`. Update adds either file
only when missing, so existing instructions remain project-owned. Add
platform leaves all guidance and documentation unchanged. These rules apply
to the shell and PowerShell commands, including updates that keep both hosts.

## Shared library migration

Create copies the version 1.2 catalog, five unit primitives and the animated
prefab from `scripts/templates/application/content/library`. The starter
plugin registers `AxisRotateComponent` in Composer and Player. Development
Composer edits the original and Player reads it. Both resolve a relative
`library-location.txt` beside the executables or macOS bundles. No catalog copy belongs in `bin/`.
Update and Add platform preserve the whole content tree, including deletions.

For a project created before shared catalogs, close the hosts and back up
the project. Follow these steps once.

1. Run **Update** with the matching engine checkout. It refreshes common
   headers, native units, SDK helpers and selected host baselines. Resolve
   host conflicts against `sdk/baseline`. For kept hosts merge the changes
   from a fresh generated project. Initialize `app::MainLoop` with
   `ApplicationMode::SdkComposer` or `SdkPlayer`. Under `BG2E_PACKAGE_PLAYER`
   use `PackagedPlayer` before calling `application::verifyPackage()`.
2. Restore the authored catalog **and** resource directory from backup if
   missing. Only for a deliberately empty project, create
   `content/library/library/`, keep a `.gitkeep` there and write
   `{"fileType":"vwgl::library","version":"1.2","root":[]}` to
   `content/library/library.json`. Restore corrupt content separately.
   Maintenance and startup never regenerate it.
3. Compare the project-owned root CMakeLists with the current template.
   Its `stage_scene` target calls `cmake/sdk/StageScene.cmake` with
   `root=${PROJECT_SOURCE_DIR}` and `output=${PROJECT_SOURCE_DIR}/bin/${slot}`.
   Both development hosts depend on this target. It deploys the locator
   even without a startup configuration or with a custom scene search path.
4. Regenerate other native units using **Add platform**. Reconfigure in
   fresh build directories and rebuild both hosts and the plugin after ABI
   changes. Restore whole matching units when transferring builds. Do not
   mix old binaries with updated headers even when release numbers match.

### Distribution checks

The packaging scripts validate the source and staged catalogs, then run
Player with the application plugin registered. Keep all scene folders under
`content/scene` for shipping. Package checks follow scene links, hidden
models, prefab sidecars, material textures and BG2 dependencies. An excluded
required file fails validation. Code can access any registered entry, so the
entire physical resource tree is staged subject to the normal exclusions.
Audit opaque plugin paths and metadata separately, including absolute paths
and dependencies with excluded extensions. Use portable relative paths.

| Product | Read-only catalog location |
| --- | --- |
| macOS | `Contents/Resources/library/library.json` |
| Windows and ordinary Linux | `library/library.json` beside Player |
| Linux AppImage | `usr/bin/library/library.json` |

Keep the sibling `library/` directory even for an empty catalog. Releases
omit the development locator. See the [SDK example](../doc/api/db/Library.md#external-sdk-example).

## Node references

Opening a document restores its saved node IDs. When upgrading an older
project, check any UUID strings saved before IDs became persistent.
**Importing a scene or duplicating a branch creates new node UUIDs.**
Component fields keep their serialized values. Use **Copy ID** on the
intended target and update stale references before packaging.
See the [Composer example](../doc/apps/draw_composer.md#node-ids-and-imported-references).

## What to check

1. After Create, open the destination in CLion or Visual Studio Code. Follow
   the generated README to build both hosts. CLion with Xcode only needs
   VULKAN_SDK. Native presets are optional. Check
   the example plugin loads. Composer should open the starter document and
   Player should simulate it. Save an edit, restart Player and verify it.
2. Before Update, add a file under shared/ and keep the scene. Update should
   preserve both. It refreshes common SDK files and both hosts by default.
   **Update replaces all of sdk/platforms/**, even on the same release.
   Back up any native units you cannot regenerate. A Debug-only Update
   leaves only the current native Debug directory.
3. For customized hosts, use `--keep-composer` or `--keep-player` or both
   (`-KeepComposer`, `-KeepPlayer`). Local changes to a selected host stop
   Update before compilation. Merge customizations manually or keep that
   host and check its compatibility with the new release.
4. Add platform must preserve Debug when adding Release. It replaces only
   the requested native units and never accepts host switches. A project
   copied without sdk/platforms/ is also valid. A mismatch in engine, SDK
   or plugin API version requires Update. Git commit identity is informational.
5. Reconfigure after maintenance. Test the other preset, edit a component
   and build deploy_plugins with the hosts closed. Restart both hosts.
   Windows packaging is covered below.

## Interrupted maintenance

A private sibling directory named .bg2e-maintain- followed by the project
key holds staged files and backups. On a normal publication failure the
updater rolls back in reverse order. If recovery is incomplete, it reports
exit 8 and the directory to preserve. Stop all writers before inspecting it.

A transaction.txt lists the destination and ordered Replace and Add paths.
If present, preserve both trees. Restore in reverse order. For Replace,
move aside an installed replacement and restore the corresponding backup
when present. A missing backup means that path was untouched or already
restored. For Add, move aside a new path only when its staged counterpart
is gone. Verify the original sdk/version.json and directory layout before
moving the scratch directory aside and retrying. A committed.txt marks a
completed publication. Without either journal, no publication has started
or rollback finished. Never copy backups over unrelated edits.

## Windows product packaging

Run `.\scripts\package_windows.ps1` **from the generated application root**.
The engine repository's similarly named script packages the engine distribution.
The application requires a matching Windows Release SDK and a physical
configured simulation scene with an enabled camera. The generated README covers
ZIP layout and the native test procedure.

For projects created before the packaging step, run Update with the Player
refresh enabled. Use `.\cmake\sdk\PackageWindows.ps1` directly if the
project-owned scripts/ directory lacks the wrapper. Update leaves custom
scripts alone. If retaining a modified Player, merge the package verification
hook from a freshly generated Player before packaging.

## macOS product packaging

From a generated application with a matching Release SDK, run
`bash scripts/package_macos.sh`. Supply `--identity NAME` for signing.
The project README describes scene preparation, Ninja packaging, ZIP verification
and native testing. The engine distribution script remains independent.

For older projects run Update with the Player refresh enabled or merge the
package check into your customized Player. Use
`bash cmake/sdk/PackageMacOS.sh` if the project-owned wrapper is absent.

## Linux product packaging

In the generated project run `bash scripts/linux_deploy_deps.sh` once,
then `bash scripts/package_appimage.sh`. The generated README covers the
build baseline, runtime requirements and clean-system checks. The engine
repository's package_appimage.sh continues to package Composer.

For older projects refresh the SDK and Player as described above. Copy
the engine's scripts/linux_deploy_deps.sh into the project's scripts/
directory if absent. After installing the tools there, use
`bash cmake/sdk/PackageAppImage.sh` if the project-owned wrapper is absent.
