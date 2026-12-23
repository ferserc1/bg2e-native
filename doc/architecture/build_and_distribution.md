# Build, shaders and distribution

## Native application SDK

[Create and maintenance](../../scripts/APPLICATION_SDK.md) export a common
SDK plus complete OS, architecture and configuration directories. Copy
whole native units only between compatible projects. Add platform checks
all three release versions and preserves the other units. Update refreshes
the common SDK and replaces the native tree. Keep customized hosts or
merge them against the matching pristine copies in `sdk/baseline/`.
Follow [interrupted maintenance](../../scripts/APPLICATION_SDK.md#interrupted-maintenance)
before retrying a failed publication. Rebuild consumers after toolchain
changes. Product archives contain Player, its module and physical resources.
See the [generated guide](../../scripts/templates/application/README.md).

Run repository scripts from the repository root. C++20 and VULKAN_SDK are required;
VULKAN_SDK defaults from the environment. Set it explicitly in IDE CMake caches
when the IDE does not inherit that environment.

| Platform | Generator and toolchain |
|---|---|
| Linux | Ninja, native compiler and required dialog/window dependencies. |
| macOS | Xcode for working native file dialogs; Ninja is usable for development but dialogs can break. Metal compiler tools are required for Metal libraries. |
| Windows | Visual Studio 17 2022, MSVC runtime and Vulkan SDK. |

Configure using the platform generator and `-DVULKAN_SDK=/path/to/sdk`, then build
that generated tree. Runtime outputs use bin/linux or bin/macos; Windows uses
configuration-specific output. Preserve shader/asset relative paths and macOS
bundled Vulkan libraries, ICD and layer resources. Code signing is disabled by
the project, so a build is not a signed distribution.

### Script build caches

SDK exports, engine packaging and standalone library updates reuse
`build-scripts/Debug` and `build-scripts/Release` in the engine checkout.
Both use `build-scripts/shaders`. Independent shader stages can compile in
parallel within one build. Dependency files track includes across draw and
bake. Run only one build script at a time per checkout.

Pass `--clean-build` or `-CleanBuild` to rebuild the selected configurations
and shared shader cache. IDE build trees are separate. Windows scripts use
a temporary `subst` drive for shorter paths. See [packaging](../../scripts/PACKAGING.md)
for cache invalidation and drive recovery.

## Geometry builder dependency

The engine privately links a vendored serial Manifold 3.5.5 static target.
Geometry builder consumers include the `bg2e/geobuild` headers and link
the engine. The SDK exposes no Manifold headers or link target. The
distribution includes the license and third-party notices under
`licenses/manifold`. See the [vendoring record](../../lib/third_party/manifold/UPSTREAM.md).

## Paired native shaders

Engine shader sources are `shaders/src/draw` and `shaders/src/bake`, with explicit
Vulkan GLSL and Metal stages. CMake aggregates both trees, preserves unique Metal
intermediates and refreshes bundle resources on shader-only changes. Runtime
shader roots contain draw/ and bake/ with matching paths. Retired flat GLSL
frontends are no longer part of the workflow. Reused output directories may still
contain obsolete artifacts; use fresh packaging output to establish absence.
Optional FFX and SMAA resources retain their own availability rules.
See [ShaderLibraries](../api/gpu/ShaderLibraries.md).

## Distribution and external applications

[Packaging scripts](../../scripts/PACKAGING.md) build fresh distribution trees
and include four applications by default, model_edit, bg2e_composer, bg2e_player and
lightmap_generator. They require a valid SDK, an external destination and a
clean checkout by default; use only flags supported by the selected script.

Use scripts/create_standalone_project.sh TARGET [NAME] or the PowerShell sibling
for an external precompiled-library project. The template uses the draw deferred
renderer. Keep copied headers, platform library, assets and paired shader/helper
resources together. scripts/update_libraries.sh PROJECT Debug|Release (or its
PowerShell sibling) is intended to refresh the engine library/headers/shaders/helper.
After shader preflight, its copy phase replaces
engine draw/bake shader directories while preserving custom application resources
outside them; refresh is not transactional. Platform library lookup follows current
configuration-specific paths and macOS fallbacks.

Build, install, package, launch and standalone creator execution are separate
validation activities. Source inspection of registrations or scripts does not
establish a native execution result.

## Standalone shader preflight

Creators and updaters check the canonical paired shader paths
`draw/raster/gbuffer.frag.spv` and `bake/uv_surface/surface.frag.spv` before copying.
The shell scripts also require the corresponding `.metallib` files on macOS.
Build current sources first; these checks establish file presence, not binary/header
ABI compatibility. See [packaging details](../../scripts/PACKAGING.md#standalone-shader-preflight).

## Package scope by platform

Linux emits .tar.gz and alone offers --allow-dirty/--overwrite; macOS and Windows
emit .zip and require a clean checkout with unused output paths. Linux retains
only the engine among installed top-level shared libraries and relies on target
system dependencies. Windows resolves non-system DLL imports/compiler runtimes;
macOS retains bundle runtime rules. Application packaging disables examples/tests,
so draw_offscreen_application is not included by those default scripts. None of
these source rules establishes successful installation, relocation or execution.

## CPU physics distribution

[Private build wiring](../../lib/cmake/jolt.cmake) builds vendored Jolt 5.3.0 statically and compiles the `bg2e_physics` object adapter with the same precision configuration. [The engine](../../lib/CMakeLists.txt) links the implementation privately. `BG2E_PHYSICS_DOUBLE_PRECISION` defaults to OFF. Changing it requires reconfiguration and rebuilding the backend and adapter. Query the linked choice with [Runtime::usesDoublePositions](../api/physics/World.md). Public position types stay double.

The backend and adapter hide internal C++ symbols on macOS and Linux. Public declarations retain default visibility there and use the engine export convention on Windows. SDK clients include `bg2e/physics/all.hpp` and link bg2e. No separate Jolt shared library or JPH headers are required. Distribution installs the [MIT license](../../lib/third_party/jolt/LICENSE) under `licenses/jolt/LICENSE`. See [packaging](../../scripts/PACKAGING.md).

## Release versions

Release maintainers edit the root `version.json` before publishing. Each
object contains exactly three decimal integers from 0 through 2147483647.
Evaluate each object independently and apply its highest increment once.
Reset lower fields to zero. For example, from 4.2.3 a bug fix, optimization
or shader correction yields 4.2.4, an additive API yields 4.3.0 and removing
a public function or changing incompatible behavior yields 5.0.0.

- **engine** covers the library, compiled dependencies and shaders. Any change
  to released code requires a fresh number. Documentation, example and host
  changes alone do not. Engine 4.0.0 replaces the 3.0.0 version API and layout.
- **sdk** covers project creation, maintenance and packaging.
- **plugins** covers the engine plugin API. Application and plugin authors
  maintain their own product versions.

### Changes from v4.0.0 through v4.3.0

| Engine | SDK | Plugin API | Changes |
|---|---|---|---|
| 4.0.0 | 1.0.0 | 1.1.0 | Starting versions for the application SDK and editable plugin components. |
| 4.1.0–4.1.1 | 1.1.0 | 1.2.0 | [Shared catalogs and prefabs](../api/db/Library.md), [plugin file dependency declarations](../api/plugin/ComponentRegistrar.md#components-without-file-references) and [recovery from invalid transforms](../api/draw/RendererDeferred.md#invalid-transforms-during-editing). |
| 4.2.0–4.2.2 | 1.1.0–1.1.1 | 1.2.0 | [Physics frequency and continuous collision detection](../apps/composer/simulation.md), camera gizmo correction, [script build caches](#script-build-caches) and [node selection after creation](../apps/draw_composer.md#scene-editing). |
| 4.3.0 | 1.2.0 | 1.2.0 | [Project settings in Composer](../apps/draw_composer.md#project-scenes-in-sdk-composer) and [scene switching in Player](../api/scene/Scene.md#project-scenes). |

For an older application, follow the [shared library migration](../../scripts/APPLICATION_SDK.md#shared-library-migration)
and merge changes into any hosts retained during Update. Check the three
versions in the project's `sdk/version.json` against the engine checkout.
Use the release checklist below to verify native builds and packages for
each target platform.

### Release checklist

1. Review all three increments, public layout changes, ABI identity and
   persisted scene compatibility. Never reuse a release for changed sources.
2. Configure and rebuild each native SDK. After a toolchain change rebuild
   the engine, applications and modules together. Check generated headers,
   installed records, runtime queries and the shared About dialog.
3. Before adding a native platform, include `cmake/Versions.cmake` and call
   `bg2e_check_platform_versions(project_record platform_record)` with paths to
   the two version files. Any unequal triple requires Update. Git, timestamps
   and hashes are provenance only. Reusing an unpublished number hides edits.
4. Verify native ABI diagnostics and plugin rejection cases on each platform.
   Matching releases alone cannot establish binary compatibility.

For existing projects, refresh the precompiled library and headers with the
platform's update_libraries script, migrate [version calls](../api/index.md#loaded-library-versions),
reconfigure and rebuild every consumer. Mixing pre-4 hosts or plugins with
the new binaries is unsupported. Custom builds must supply VersionConfig.hpp
from the paired SDK even when using the build-options fallback.
