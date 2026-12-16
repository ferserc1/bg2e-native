# Phase 3 — Native SDK creation, maintenance and delivery

See the [shared command and manifest contract](contract.md).

**Entry** Complete [versioning](../versioning/summary.md) and [Composer](../composer/summary.md), including [test repair](../composer/step_08.md). Confirm CMake and template edit permission for this phase. Keep existing create_standalone_project, update_libraries and engine distribution workflows available. Use scripts/PACKAGING.md, cmake/PLUGINS.md, doc/architecture/build_and_distribution.md and doc/tutorials/bg2e_player/README.md as starting points. Check source before reusing helpers.

## Commands and ownership

Proposed entry points under the engine's scripts directory are create_application_project and update_application_project, each with a Bash .sh front end for Linux/macOS and a PowerShell .ps1 front end for Windows. Put shared rules in CMake script mode. Avoid Python and Node dependencies. Generated projects carry their own native product packaging scripts. For Create, Update and Add platform, omitting the configuration builds both Debug and Release. Selecting Debug or Release builds only that configuration.

| Operation | Create | Update | Add platform |
|---|---|---|---|
| Destination | New project | Existing project | Existing project |
| SDK release record | Current source | Explicit release change allowed | Exact match of engine, SDK and plugin API versions before building |
| Native engine build | Fresh | Fresh | Fresh, also for regenerating an existing platform |
| Shared headers, assets and SDK helpers | Initialize | Refresh | Preserve |
| Host sources | Both | Both by default, individually selectable | Always preserve both |
| Common version record | Initialize | Replace on success | Preserve |
| Native artifacts | Current OS | Replace the entire sdk/platforms/ tree with the new native output | Add or replace only the requested native directories |
| Application plugin, content and customizations | Initialize | Protect | Protect |

A full release change includes engine build, headers, compiled shaders, binaries and updated host sources by default. Explicit host exclusions leave compatibility testing to the maintainer. A difference in the engine, SDK or plugin API version requires Update. A different Git commit alone is allowed. No automatic hashes or ABI-based release selection. Keep the paired native profile and the existing loader checks, including the exact SDK comparison.

## Application layout

| Relative path | Owner and role |
|---|---|
| CMakeLists.txt, CMakePresets.json, README.md, .gitignore | Project entry, IDE setup and developer workflow |
| cmake/ | Bundled import, runtime staging, dependency finders and plugin helpers, separated from user overrides |
| sdk/version.json | Shared copy of the three release triples from engine root version.json |
| sdk/include/, sdk/assets/, licenses/ | Common SDK headers including version data, engine assets and license notices |
| `sdk/platforms/<os>_<architecture>_<configuration>/` | Native payload containing lib/, shaders/, include/, bg2e-sdk.cmake and build-info.json |
| apps/composer/, apps/player/ | Editable complete host sources and standalone target definitions |
| plugin/ | Application-owned entry point, headers and component sources |
| shared/ | Project-owned interface headers shared by Composer and the plugin |
| editor/ | Project-owned tools and commands compiled into Composer only |
| content/scene/, content/assets/, content/shaders/ | Authoritative scene folder and application resources |
| packaging/, scripts/ | Product identity, icons, platform metadata and packaging tools |
| build/, bin/, dist/ | Local build trees, executables and deliverables |

Create alone installs the [startup scene and configuration](contract.md#startup-scenes).
The SDK validation project must verify the two startup roles before adding examples.

Each native directory is one transferable unit, for example `sdk/platforms/macos_arm64_Debug/`. An absent, empty or populated `sdk/platforms/` is valid for both maintenance modes. Building or packaging requires the matching native directory. The generated project uses the installed SDK independently of the original engine checkout.

Create writes a default `.gitignore` for compiled outputs, `/sdk/platforms/`, `/build/`, `/bin/` and `/dist/`. The developer controls version management and may change these exclusions to commit binaries. Project scripts never initialize, inspect or modify a project repository through Git. Engine build provenance remains separate.

After cloning or copying the project, the developer may restore any original native directories manually. To supply the current platform, copy a matching complete directory or run Add platform from the matching engine source tree. Update removes every previous native directory on success, including manually copied ones. Restore other platforms from matching builds or regenerate them with Add platform.

## Platform rules

| Platform | Generator | Development lookup | Release format |
|---|---|---|---|
| Linux | Ninja | Shared executable directory, engine beside hosts, plugins/ | AppImage, optional portable archive |
| Windows | Visual Studio 17 2022 x64 | Shared executable directory, DLLs beside hosts, plugins/ | Portable ZIP |
| macOS | Xcode for SDK export and distribution, Xcode or Ninja for development | Separate bundles, same module deployed to each | .app in ZIP |

Use C++20 and the repository CMake minimum. Respect Vulkan SDK discovery, macOS minimum deployment target, native dialog constraints, runtime settings and per-configuration output paths.

## Implementation order

1. [Specify the CLI, manifests and ownership boundaries](step_01.md)
2. [Build and export a clean native SDK](step_02.md)
3. [Generate the independent project and IDE configuration](step_03.md)
4. [Import the native engine and deploy one module to both hosts](step_04.md)
5. [Integrate editable content and application identity](step_05.md)
6. [Implement Update and Add platform safely](step_06.md)
7. [Prepare shared distribution checks and Windows ZIP](step_07.md)
8. [Package and verify the macOS application](step_08.md)
9. [Package and verify the Linux AppImage](step_09.md)
   - Completed and validated by the developer — [Startup scenes and Editor Camera](contract.md#startup-scenes).
10. [Generate the SDK validation project and hand it to the developer](step_10.md) — Generated on macOS. See [progress](../progress.md) for pending acceptance.

Follow the [resume protocol](../summary.md#resume-protocol) after every step. All builds and runtime checks require explicit authorization.
