# Application packages

For independent application projects see [Create, Update and Add platform](APPLICATION_SDK.md).

Run product wrappers inside the **generated project** with a Release SDK.
Windows and macOS produce Player ZIPs and Linux produces an AppImage under
`dist/`. See the [product instructions](templates/application/README.md).
The commands below run in the engine checkout and package engine artifacts.

Windows (run from a Visual Studio 2022 developer PowerShell with CMake on PATH):

```powershell
.\scripts\package_windows.ps1 -Configuration Debug -Destination C:\packages
.\scripts\package_windows.ps1 -Configuration Release -Destination C:\packages\release -VulkanSdk C:\VulkanSDK\1.4.xxx.0
```

macOS and Linux:

```sh
bash scripts/package_macos.sh Debug /existing/package/directory "$VULKAN_SDK"
bash scripts/package_macos.sh --identity "Developer ID Application: Example (TEAMID)" Release /existing/package/directory "$VULKAN_SDK"
bash scripts/package_linux.sh Release /existing/package/directory "$VULKAN_SDK"
```

Configuration and destination are mandatory; there is no implicit Release default.
Use the CLI supported by the selected platform:

| Platform | Script and generator | Archive | Optional behavior |
|---|---|---|---|
| Linux | package_linux.sh; Ninja | `.tar.gz` | `--allow-dirty`, `--overwrite` and `--clean-build` before positional arguments. |
| macOS | package_macos.sh; Ninja | `.zip` | Optional `--identity NAME` and `--clean-build`; no dirty-check bypass or overwrite flag. |
| Windows | package_windows.ps1; Visual Studio 17 2022, x64 | `.zip` | Optional `-VulkanSdk` and `-CleanBuild`; no dirty-check bypass or overwrite switch. |

Clean-checkout validation
includes staged, unstaged and untracked changes, excluding ignored files. Linux
can explicitly bypass the working-tree check with --allow-dirty; its package name
and build-info still identify HEAD and do not encode uncommitted modifications.
A packaging instruction is not an instruction to commit unrelated work.

Destinations must be outside the repository. Linux/macOS require an existing
destination directory; Windows creates its package directory under the supplied
external destination. Existing folder/archive paths are rejected except for
Linux's explicit --overwrite, which removes those named outputs before building.

Engine packaging, SDK exports and standalone library updates share persistent
`build-scripts/Debug` and `build-scripts/Release` trees, and the engine's
GLSL/Metal shader cache in `build-scripts/shaders`. The per-stage depfiles track actual included files, including dependencies between draw and bake. The cache is ignored by Git
and is separate from IDE build trees. Package installs use the selected cache's
products and a new package directory. Pass `--clean-build` (shell) or
`-CleanBuild` (PowerShell) to discard the selected configuration and shared
shader cache before building. Do not execute multiple build scripts at the same
time in the same checkout. Changes to toolchain identity, SDK location or
Windows drive assignment invalidate the affected cache automatically.

Windows scripts use `subst` to shorten source and build paths. They remember the
last free drive letter in the local cache, select an available letter from Z
through D when necessary, and release their mapping on exit. No administrative
privileges are required. If a script is forcibly terminated, a mapping may need
to be removed manually using `subst <letter>: /D` after verifying its target.

Engine packaging builds bg2e_distribution with examples/tests OFF and
BG2E_PACKAGE_APPS ON. CMake recursively collects
executable targets under apps/: model_edit, bg2e_composer, bg2e_player and lightmap_generator.
Their presence is checked after Distribution install. The camera export tool is
an example and is not included by these default application-package scripts.

The unpacked folder is bg2engine_<12-character-or-longer-local-HEAD-hash>.
build-info.json records the full commit and configuration. Linux emits a matching
.tar.gz; macOS and Windows emit .zip. Use distinct destinations for Debug/Release
of the same commit. Archives contain the named folder. No fetch or remote checkout
occurs. Dirty Linux builds do not make the commit a complete input identifier.

Linux stages install/archive in a private temporary directory before moving them to the
destination. It removes top-level external .so files copied by CMake, retaining
only libbg2e.so variants. Target hosts must provide compatible external graphics,
SDL/desktop and C++ runtime libraries; the executable-relative RPATH locates the
engine, not a bundled distribution of the host system stack. macOS/Windows install
directly into the destination package; failure can leave partial output to inspect.
These procedures do not promise atomic package replacement or power-loss durability.

macOS retains the existing app bundle Vulkan/MoltenVK/SDL/resource rules and
project-disabled build-time code signing. Ninja schedules the independent shader stages in parallel. With `--identity NAME`, the packaging
script signs all packaged Mach-O files (including embedded engine and third-party
libraries), then nested bundles from the inside out, and verifies application
signatures before creating the ZIP. The identity must already be installed and
available in the signing keychain. Signing or verification failure aborts packaging.
Without `--identity`, signing is skipped. This step does not perform notarization.
Windows packages
executables, engine DLL, resolved non-system imported DLLs, compiler redistributable
runtime, shaders/assets and Debug PDBs. Import/static libraries and build
intermediates are excluded. The engine uses /MD in both configurations, so Debug
symbols do not imply a debug CRT. Binary dependency scanning cannot discover every
dynamically loaded plugin/layer; compatible driver/runtime deployment still matters.

All scripts guard against a changed HEAD during the build. macOS/Windows and clean
Linux builds also recheck the working tree. Native package/relocation validation
remains project-lead work; source inspection is not a package execution result.

## macOS Vulkan SDK path and SDL2

The macOS CMake modules expect the platform SDK directory containing
`include/` and `lib/`, for example `~/VulkanSDK/1.4.313.1/macOS`.
The packaging script also accepts the parent version directory
(`~/VulkanSDK/1.4.313.1`): when the Vulkan headers are under its `macOS/`
subdirectory, it selects that subdirectory and prints the resolved SDK path.
This applies both to the optional SDK argument and to the `VULKAN_SDK`
environment variable.

Install SDL2 with the Vulkan SDK installer. The selected platform SDK must contain
`include/SDL2/SDL.h` and the SDL2 dynamic library in `lib/`. Packaging uses the
repository's `cmake/FindSDL2.cmake`, which searches the selected SDK on macOS
and excludes default Homebrew locations. A CLion configuration should use the
same platform SDK path. For example:

```sh
bash scripts/package_macos.sh Release /existing/package/directory \
    "$HOME/VulkanSDK/1.4.313.1/macOS"
```

## macOS signing identities

Xcode uses signing identities stored in the macOS keychain. An identity consists
of a signing certificate and its matching private key; installing only the
certificate is not sufficient. Use Apple's `security` command-line tool to list
valid identities available for code signing:

```sh
security find-identity -v -p codesigning
```

Example output (illustrative values):

```text
  1) 0123456789ABCDEF0123456789ABCDEF01234567 "Developer ID Application: Example Studio (ABCDE12345)"
     1 valid identities found
```

Pass the complete name between the output's quotation marks to `--identity`,
including the certificate type, organization name and parenthesized team ID.
Keep it quoted as one shell argument. Do not pass the list index (`1)`), your
Apple account email, or the team ID alone. For the example above, run from the
repository root, using an existing destination outside the repository:

```sh
bash scripts/package_macos.sh \
    --identity "Developer ID Application: Example Studio (ABCDE12345)" \
    Release /existing/package/directory "$VULKAN_SDK"
```

The script passes this identity to `codesign --force --sign` for the installed
native code and bundles, then runs `codesign --verify --deep --strict --verbose=2`
on the applications before archiving. To inspect one resulting application's
signature manually, substitute the actual package directory:

```sh
codesign --display --verbose=4 /existing/package/directory/bg2engine_0123456789ab/model_edit.app
```

Replace the illustrative `bg2engine_0123456789ab` with the generated directory name before running the
command. If `security` reports `0 valid identities found`, make sure the intended
certificate and private key are installed in an accessible, unlocked keychain.
Use Xcode's account/certificate management or Keychain Access to inspect them,
then rerun the listing. Omitting `--identity` skips the signing step entirely.

See Apple's [distribution signing instructions](https://developer.apple.com/documentation/xcode/creating-distribution-signed-code-for-the-mac)
for details about identity selection and command-line signing.

## Production draw/bake shader resources

The engine also installs the paired native `shaders/draw` and `shaders/bake`
trees through the RuntimeShaders component. Preserve their relative paths in
packages and precompiled-library projects; stage filenames are not globally
unique. The paired aggregate compiles both source trees and application resource
refresh copies both even on shader-only rebuilds. On macOS the active bundle must
contain `bake/uv_surface/surface.vert.metallib`; Vulkan uses the matching `.spv`.
After updating an older checkout with missing bake registration, reload CMake
and rebuild the application, then use its refreshed bundle. See
[shader deployment](../doc/api/gpu/ShaderLibraries.md#engine-paired-drawbake-deployment)
and [draw_lightmaps](../doc/apps/draw_lightmaps.md#build-and-resources). Resource deployment itself does not execute baking or export. The delivered
[bake scheduler/writer](../doc/api/bake/StandaloneBakeBatch.md) and camera CLI
provide those distinct application workflows.

The [draw offscreen CLI](../doc/apps/draw_offscreen_application.md#build-and-resources)
is registered as `draw_offscreen_application` using the standard example resource
helper. Keep native draw shaders, scene assets and platform runtime libraries
with its executable/bundle. It writes one completed camera PNG; the common resource
packaging helper does not itself implement scene-image export or standalone bake
batch output. Packaging/install/standalone coverage remains subject to the actual
selected script component and target configuration; registration alone does not
establish that every distribution variant contains the example.


## Draw standalone lightmap generator product validation

`lightmap_generator` is an application target under `apps/lightmap_generator`. Standard
bundle_app rules supply native libraries/assets and paired draw/bake shader trees;
recursive Distribution discovery includes it alongside `model_edit` and
`bg2e_composer`. RuntimeShaders installs both paired trees. No special package
script or alternate shader layout is needed for the new CLI.

Registration is source evidence only. On actual supported hosts validate fresh
and shader-only builds, active bundle resources, installed Distribution and
RuntimeShaders contents, and a relocated headless job. In particular inspect
bake/uv_surface/surface.vert.metallib on Metal and its .spv peer on Vulkan at the
**executed** shader root, not just the build source tree. Record backend/device,
exact package/component/command, exit code and exported artifacts.

Successful jobs publish lightmaps.json pointing to a complete unique output
generation. Preserve that layout and independent native model sidecars when
moving job output; these outputs are not engine runtime assets. The read-only
[independent artifact inspector](../tests/bake/product/README.md) checks PNG/native
HDR maps, metadata and model material sidecars; draw engine geometry reload and
other image decoders remain separate lead checks. See the
[M08-05 evidence matrix](../docs/render_to_draw/plan/milestone_08_lightmap_generator/product-validation.md).
No backend/package success or measured performance is implied by registration or
synthetic inspector tests. Package scripts retain their existing clean-checkout,
destination and platform-generator requirements.

## Canonical renderer and standalone refresh

The engine now builds and deploys only the paired `shaders/draw/` and
`shaders/bake/` libraries. Native Vulkan/Metal SDK files, optional FidelityFX
linkage and SMAA tables/licenses remain required. Engine shader compilation uses
separate tree targets with the shared `bg2e_paired_shaders` aggregate; app bundles
refresh both trees on shader-only rebuilds. Flat legacy shaders and old example
sources/compiler frontends have been retired. Reconfigure existing build trees
before building after this source removal.

Applications live directly in `apps/bg2e_composer`, `apps/bg2e_player`, `apps/model_edit` and
`apps/lightmap_generator`. Packaging scripts verify that all four installed
executables are present (inside their app bundles on macOS).

New packages collect the four registered `model_edit`, `bg2e_composer`, `bg2e_player`
and `lightmap_generator` products. Their IDs/preferences/server behavior are
unchanged. Non-Apple install rules copy the authoritative assets and paired engine
trees, plus any target-specific shader directory; stale flat build outputs are
not engine distribution inputs. Apple retains native bundle/SDK resource rules.

Standalone creators copy canonical headers, the deferred draw template and only
the two paired engine shader trees. They require representative G-buffer and UV
surface SPIR-V files; macOS also requires their Metal libraries. macOS library
lookup accepts the root output or Xcode Release/Debug output (root first, then
Release, then Debug). Rebuild current sources before creating a project: these
checks establish file presence, not binary/header ABI compatibility.

Both library updaters now refresh headers, the current-platform library, complete
draw/bake shader trees and standalone_utils.cmake together. The shader source is
PRODUCT_DIR/shaders even with multi-configuration binary subdirectories. draw/
and bake/ are engine-owned and replaced; custom application resources outside
those two trees are preserved. Historical flat/custom files in an existing
standalone project are left alone and no longer bundled as engine shaders.
The update is not transactional: a copy failure can require rerunning it. Existing
build-producing behavior is unchanged; do not execute an updater merely to inspect
its source. Build/package/standalone launch validation remains project-lead-owned.

## Standalone shader preflight

The shell and PowerShell creators/updaters require the canonical paired stages
`draw/raster/gbuffer.frag.spv` and `bake/uv_surface/surface.frag.spv`. Shell scripts
also require their `.metallib` counterparts on macOS. Creators check these files
before writing the project; updaters check them after building and before copying.
Build current sources first. File presence does not establish binary/header ABI
compatibility or successful standalone execution.

## Plugin SDK and generated application plugin

Standalone creators now generate `plugin/src/ApplicationPlugin.cpp` and a
`<project-name>_plugin` target through the shared `bg2e_add_plugin` helper. The
empty plugin registers no components and is discovered automatically from the
application-private plugin directory. Its README explains how to add components,
reflection and application shutdown cleanup.

The engine configure step produces `PRODUCT_DIR/sdk/include/bg2e/plugin/BuildConfig.hpp`
and `PRODUCT_DIR/sdk/bg2e-sdk.cmake`. Creators require both and copy the build header
on top of the public source-header tree. Both updaters refresh the generated header,
manifest, shared `plugins.cmake` and runtime deployment script alongside the binary.
The generated SDK files must belong to the copied binary; merely having files on
disk cannot establish that an older binary was rebuilt with the current headers.
SDK/ABI comparison at plugin loading remains authoritative. Use matching compiler,
architecture, standard library, runtime and ABI options; configuration directory
names alone are not an ABI guarantee.

Distribution installation now includes public headers, the paired generated SDK
header, manifest and shared plugin/deployment helpers. The existing packaging
scripts already install the Distribution component, so they need no separate
plugin-only build or copy phase. The generators/updaters themselves remain explicit
user-run commands; none are executed as part of source review.

`cmake/PLUGINS.md` documents application output isolation, engine runtime staging,
plugin target arguments, dependency direction and imported-engine properties.
Generated projects require CMake 3.23 or later. Library updating older standalone
projects refreshes their helper/profile support but does not overwrite user app
sources or inject a new plugin target into their CMake files.

## Linux AppImage for Composer

Run the dependency script once to download the pinned linuxdeploy AppImage
(including the AppImage output plugin) and GTK plugin into the ignored
`scripts/linuxdeploy/` directory. Downloads are verified with SHA-256.
From a clean checkout, run:

```sh
./scripts/linux_deploy_deps.sh
./scripts/package_appimage.sh /existing/package/directory
```

To test uncommitted changes, pass `--allow-dirty` before the destination.

This builds the normal Release folder and tarball, then creates
`bg2e_composer-<commit>-<architecture>.AppImage` in the same destination.
Composer, assets and shaders share the image's `usr/bin` directory. Dependencies
are collected on the build host. Target machines need a compatible architecture,
glibc and C++ runtime, and a working Vulkan driver.

## CPU physics

The engine privately links static Jolt. Include `licenses/jolt/LICENSE` in distributed packages. Both shell and PowerShell standalone creation and library update scripts copy the license. The [build notes](../doc/architecture/build_and_distribution.md#cpu-physics-distribution) cover precision and symbol visibility.

## SDK release identity

Distribution installs `cmake/version.json` and `cmake/Versions.cmake` with
the SDK profile and `include/bg2e/VersionConfig.hpp`. Legacy creators and
updaters also copy the record to `cmake/version.json` and the header to
`include/bg2e`. Preserve these files with their native binary. The archive's
Git suffix identifies provenance. Follow the [release checklist](../doc/architecture/build_and_distribution.md#release-versions)
for release matching and migration.
