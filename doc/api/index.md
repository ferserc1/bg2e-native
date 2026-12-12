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
- [Library catalogs](db/Library.md) and [library widgets](ui/Library_Widgets.md).
- [Manipulation](manipulation/index.md), [utilities](utils/index.md), [UI](ui/index.md).
- [Geometry builder](geobuild/index.md) and [builder scene publication](scene/GeometryBuilderComponent.md).
- [Reflection](reflection/index.md), [geometry](geo/index.md), [JSON](json/index.md).
- [Editable text](scene/TextComponent.md): [CPU data](base/Text.md), [font resources](scene/TextFontComponent.md), [paragraph rasterization](base/TextRasterizer.md) and the [runnable beginner tutorial](../tutorials/text/README.md).

See [migration](../migration_to_draw.md), [draw tutorials](../tutorials/draw/index.md)
and [build/distribution](../architecture/build_and_distribution.md).
