# Engine API

Production scene rendering uses draw over Vulkan or Metal; GPU provides the
low-level backend abstraction. Root `<bg2e/all.hpp>` exports the current modules.

- [Physics](physics/index.md) covers CPU worlds, collision geometry, rigid bodies and virtual characters.

- [Plugins](plugin/index.md): native SDK/ABI contracts, component registration, automatic discovery and programmer-owned unloading.
- [Base](base/index.md): CPU data, platform services, dynamic libraries, timers and profiling.
- [Draw](draw/index.md): lifecycle, renderer, resources, effects and settings.
- [GPU](gpu/index.md): devices, commands, capabilities, native boundaries and GUI bridge.
- [Bake](bake/index.md): integrated/standalone UV jobs, settings and typed output.
- [Application](app/index.md), [scene](scene/index.md), [DB](db/index.md).
- [Startup scenes](scene/Scene.md#startup-scenes), [node identity](scene/index.md#node-identity-and-view-selection) and [editable application components](scene/ComponentEditing.md).
- [Library catalogs](db/Library.md), [typed SDK lookup](db/Library.md#typed-sdk-lookup), [prefabs](db/Library.md#sdk-prefabs) and [library widgets](ui/Library_Widgets.md).
- [Manipulation](manipulation/index.md), [utilities](utils/index.md), [UI](ui/index.md).
- [Geometry builder](geobuild/index.md) and [builder scene publication](scene/GeometryBuilderComponent.md).
- [Reflection](reflection/index.md), [geometry](geo/index.md), [JSON](json/index.md).
- [Editable text](scene/TextComponent.md): [CPU data](base/Text.md), [font resources](scene/TextFontComponent.md), [paragraph rasterization](base/TextRasterizer.md) and the [runnable beginner tutorial](../tutorials/text/README.md).

See [migration](../migration_to_draw.md), [draw tutorials](../tutorials/draw/index.md)
and [build/distribution](../architecture/build_and_distribution.md).

## Loaded library versions

Include `<bg2e/version.hpp>` or the umbrella header. In namespace `bg2e`,
`getEngineVersion()`, `getSDKVersion()` and `getPluginAPIVersion()` return
`Version` by value with three `int` fields in order, `major`, `minor`, `patch`.
`getVersionCommit()` returns the full Git hash or `"unknown"`.
`getBuildType()` returns `"debug"` for Debug and `"release"` otherwise.
Both return null-terminated `const char*` valid until library unload.
All five functions are exported and `noexcept`.

Engine 4 removes `getVersion()` and the two string views in `Version`.
Use `getEngineVersion()` for the numeric release and query metadata separately.
Rebuild all consumers after [updating the SDK](../architecture/build_and_distribution.md#release-versions).
