# bg2 engine documentation

The on-disk contract is covered in the
[drawable scene format](api/db/DrawableSceneFormat.md).

Draw is the production scene renderer over Vulkan or Metal. Start with the
[API index](api/index.md), [draw tutorials](tutorials/draw/index.md) and
[applications](apps/index.md). GPU tutorials cover lower-level resources.

- [Application SDK quickstart](sdk_quickstart_part_1.md) builds a light trigger and an animated sign in CLion or from the terminal and covers native SDK updates and distribution.
- [Build and customize bg2e_player](tutorials/bg2e_player/README.md) to play a Composer scene directly.
- [CPU physics](api/physics/index.md), [simulation architecture](architecture/physics.md) and [Composer walkthrough](apps/composer/simulation.md)

- [Plugin tutorials](tutorials/plugins/index.md): [automatic component plugins](tutorials/plugins/plugin.md) and the [raw dynamic-library example](tutorials/plugins/dynamic_library.md)
- [Editable Hello World text](tutorials/text/README.md): beginner walkthrough, complete windowed source, font resources and directional glyph shadows.
- [Architecture](architecture/index.md) and [window configuration](window_api.md)
- [Migration and breaking changes](migration_to_draw.md)
- [Build, native shaders and distribution](architecture/build_and_distribution.md)
- [Deferred rendering](deferred_render_model.md) and [application delegates](delegate_system.md)
- [Lightmaps](lightmap_baking.md) and [standalone baking](tutorials/draw/standalone_lightmaps.md)
- [Safe scene updates](safe_update_scene.md), [workspace layout](workspace_api.md), [workspace architecture](architecture/workspaces.md), [input](input_delegate.md)
- [Composer operations with progress](architecture/composer_blocking_operations.md) and [environment capture settings](api/scene/EnvironmentCaptureComponent.md)
- [Geometry builder](architecture/geometry_builder.md) and [Composer Volume workflow](apps/composer/volume.md)
- [Resource reuse and profiling](architecture/production_performance.md)

API availability and native/backend capability are separate. Documentation snippets
are source-based; native build/runtime/package validation belongs to the project lead.


- [Drawable caches and instances](architecture/drawable_caches_and_instances.md):
  shared geometry/BLAS, independent materials, document lifecycle, export and cleanup.
