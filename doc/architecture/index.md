# Architecture

For JSON fields and the BG2 dependency chain, see the
[drawable scene format](../api/db/DrawableSceneFormat.md).

- [Physics and Simulation](physics.md) covers fixed steps, transfer, preview ownership and restoration.

- [Exclusive operations with progress in Composer](composer_blocking_operations.md) covers scene opening, environment export and GPU polling between presentations.

- [Workspaces in Composer](workspaces.md), [shared catalog session](workspaces.md#shared-catalog-session), and [geometry builder architecture](geometry_builder.md).

- [Command/memento editing](command-memento/index.md): reusable app history API,
  optional SDK sessions, and Composer's retained scene/resource integration.

- [Lightmaps](lightmaps/index.md): UV atlas construction, surface projection, lighting-pass integration, accumulation, execution contexts, previews and output/material limits.
- [MainLoop, render, draw and gpu](MainLoop_render_draw_gpu.md): application lifecycle and graphics framework ownership.

- [À-Trous filtering for indirect GI](a-trous-gi.md) covers the shared camera and lightmap compute phase.

- [HDR bloom](draw_bloom.md): final HDR extraction, Dual filtering, dedicated pyramid ownership and temporal integration.

- [Draw advanced lighting](draw_advanced_lighting.md): native capability split, public surfaces/signals, histories/filtering and ownership.

- [Integrated draw/bake lightmaps](draw_integrated_lightmaps.md): sample/result
  lifecycle, UV2 replacement and explicit RGB indirect material adoption.

- [Headless draw and camera accumulation](draw_offscreen_rendering.md): context
  ownership, exact completed samples, final-only conversion and PNG policy.


- [Standalone UV batch ownership and publication](draw_standalone_lightmaps.md):
  private assembly, frozen serial jobs, typed maps, complete models and final manifest.

- [Production build/distribution](build_and_distribution.md)
- [Resource reuse and profiling](production_performance.md)

- [Drawable caches and instances](drawable_caches_and_instances.md): resource identity, exclusive ownership, independent appearance, shared raster/BLAS, export and cleanup protection.
