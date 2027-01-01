# Working on this bg2e application

This C++20 project uses a prebuilt bg2e SDK. Composer edits scenes and runs an isolated simulation. Player runs the saved application. Both load the same application plugin. Start with [README.md](README.md) for local setup and check `application.json` for the product identity.

## Choose where the change belongs

| Requirement | Location and entry point |
| --- | --- |
| Gameplay, input, simulation, reusable scene behavior or reflected settings | Default to `plugin/src/`. Register components in `ApplicationPlugin.cpp` so they work in both hosts. CMake discovers C and C++ sources and headers recursively. |
| A tool or panel used only while authoring | Put source in `editor/`. Implement `editor/RegisterProjectTools.cpp` using `apps/composer/src/ProjectTools.hpp`. This replaces the stock registration hook. Preserve any existing tools. |
| Declarations shared by the plugin and Composer | Use headers in `shared/`. Rebuild both consumers after changing their contract. |
| Changes to Composer itself beyond the extension hook | Edit `apps/composer/src/`. Follow the existing action registry in `actions/` for commands and shortcuts. |
| Player-specific startup, window or runtime features | Edit `apps/player/src/`. Behavior needed in Composer simulation belongs in the shared plugin. |
| Scene layout, initial settings or reusable models | Edit the authored files under `content/`. Prefer Composer for scene and catalog edits. |

Host sources are compared against `sdk/baseline/` during Update. Flag host changes for the maintainer so they can merge them or use `--keep-composer` or `--keep-player` (PowerShell `-KeepComposer` or `-KeepPlayer`). Leave the baseline intact.

## Content and resources

- `content/scene/scene-config.json` selects `defaultEditScene` and `defaultSimulationScene`. Run the `stage_scene` target after changing the configuration. Save the scene before checking Player.
- `content/library/library.json` describes the shared catalog. Use the complete ID path copied in Composer, such as `primitives/sphere`, with `Node::spawnFromLibrary`. Serialized model references use `@library/primitives/sphere`. Physical file paths are relative to the appropriate resource root. Never identify resources by basename alone.
- `content/assets/` and `content/shaders/` hold application resources. Keep source changes out of generated runtime copies.
- Check stored node UUIDs after duplicating or importing branches. An ID in a string property may still point to the original node.

## Build and verification

Use the installed configuration under `sdk/platforms/<os>_<architecture>_<configuration>/`. Check `sdk/version.json` for engine, SDK and plugin API versions. Consult `sdk/include/bg2e/` for exact signatures. Include GLM through `<bg2e/math/glm.hpp>` and use the public `bg2e::ui` wrappers for UI.

Run `cmake --list-presets` from the project root. With the Vulkan SDK configured, a macOS Debug workflow is

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug --target bg2e_composer bg2e_player
```

Use `linux-debug` or `windows-debug` on those platforms. Close running hosts before rebuilding. For plugin-only iteration after the first build, build `deploy_plugins` with the same preset and restart both hosts. Check editor changes, simulation start/stop, save/reload and Player behavior as applicable.

- `CMakeLists.txt` and `CMakePresets.json` define the application build. Put machine-specific overrides in `CMakeUserPresets.json`.
- `build/`, `bin/` and `dist/` contain generated build trees, runnable hosts and distributions. Use `scripts/` for packaging commands and `packaging/` for product resources.
- Update refreshes SDK files in `sdk/`, `cmake/sdk/` and `licenses/`. It replaces all native units. Keep application changes in project sources.

## Local reference

Start with the [documentation index](sdk/doc/index.md). The [first quickstart](sdk/doc/sdk_quickstart_part_1.md) covers a trigger and Axis Rotate, [part 2](sdk/doc/sdk_quickstart_part_2.md) covers physics and object lifetime, and [part 3](sdk/doc/sdk_quickstart_part_3.md) covers the SDK library and click launcher. See also [scene updates](sdk/doc/safe_update_scene.md) and the [library API](sdk/doc/api/db/Library.md).

The documentation mirrors the engine checkout. Read paths under `scripts/templates/application/` relative to this project root and map `lib/include/` to `sdk/include/`. Links to engine implementation files, examples and SDK maintenance scripts may require the matching engine checkout. Older projects can lack starter examples because Update preserves the application plugin and content.

Use the [UI component skill](.agents/skills/bg2e-sdk-ui-component/SKILL.md) for in-world panels, displays and interactive consoles with custom widgets. Use the [component skill](.agents/skills/bg2e-sdk-component/SKILL.md) for general scene behaviors.

Update refreshes `sdk/doc/` and both SDK skill directories under `.agents/skills/` and `.claude/skills/`. Keep project-specific skills in sibling directories. Existing root instruction files are preserved.
