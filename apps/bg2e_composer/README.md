# Draw Composer

The application target is `bg2e_composer`, implemented on `bg2e::draw`.

- [Application, deployment and lifecycle guide](../../doc/apps/draw_composer.md)
- [Startup document and scene configuration](../../doc/apps/draw_composer.md#startup-document)
- [Import and export portable prefabs](../../doc/apps/draw_composer.md#portable-prefabs)
- [Copy a node UUID and repair references after import](../../doc/apps/draw_composer.md#node-ids-and-imported-references)
- [Scene, Volume, Library and Simulation workspaces](../../doc/apps/draw_composer.md#scene-volume-library-and-simulation-workspaces)
- [Toolbar customization and Window menu](../../doc/apps/draw_composer.md#toolbar-and-window-menu)
- [Workspace and action registration architecture](../../doc/architecture/workspaces.md#register-and-project-actions)
- [Guided scene workflow](../../doc/tutorials/draw/composer.md)
- [HTTP protocol](../../doc/apps/composer/import_service.md) and [draw import ownership](../../doc/apps/composer/draw_import_lifecycle.md)
- Lead checks: [scene IO](../../tests/draw/composer_io/README.md), [imports](../../tests/draw/composer_import/README.md), [integrated baking](../../tests/draw/composer_baking/README.md), [frame pacing](../../tests/draw/composer_frame_pacing/README.md)

Run `bg2e_composer [--backend vulkan|metal]` with deployed engine shaders/assets or its macOS bundle. Model Properties is on the left; Scene hierarchy/inspector is on the right. Environment/light/camera editing uses authored components. The UV/Lightmap window supports preview, selected-subtree and whole-scene integrated baking. Complete scene saves include actual GPU image resources. Standalone draw batch output remains future M08 work.

## Persistent GPU diagnostics

Use `--deep-debug` with `--backend metal` or `--backend vulkan` to enable a bounded
persistent trace in Debug or Release. The log is written beside the executable;
copy it before restarting, since a new session replaces the previous log.
See [deep debug logging](../../plans/deep-debug-tools/README.md) for file ownership,
retention, failure behavior and diagnostic limitations.

Use the Environment Capture inspector to export a panorama or six cubemap faces. See [capture settings](../../doc/api/scene/EnvironmentCaptureComponent.md) and [exclusive operations with progress](../../doc/architecture/composer_blocking_operations.md).
