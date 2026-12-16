# Application SDK command contract, format 1

## Existing workflows

Both create_standalone_project scripts consume existing bin products, with Windows preferring Release and macOS also checking configuration subdirectories. The shader and SDK roots are shared across configurations. Both update_libraries scripts build bg2e for one configuration in build-update-libraries and overwrite common headers, including the generated profile. Reuse their paired shader probes and target selection. Keep the two generated headers and profile **inside each native unit**.

The Linux, macOS and Windows package scripts use private builds, PRODUCT_DIR and the Distribution install component. Reuse isolation and native generators. Distribution includes applications and its build-info is insufficient for importing an SDK. None of these seven scripts changes.

## Arguments

Run scripts from the engine's scripts directory or by path. Bash uses the following grammar.

```text
create_application_project.sh --destination PATH --name NAME --id ID [common]
update_application_project.sh --destination PATH --mode update|add-platform [--keep-composer] [--keep-player] [common]
common = [--configuration Debug|Release] [--vulkan-sdk PATH]
```

PowerShell uses the same basenames with .ps1 and named parameters -Destination, -Name, -Id, -Mode, -KeepComposer, -KeepPlayer, -Configuration and -VulkanSdk. Values have the same spelling. Reject unknown, positional, repeated, empty or conflicting arguments. Keep switches are Update-only. Omitted configuration selects Debug then Release. Resolve SDK override before VULKAN_SDK. Require a native toolchain, CMake 3.23+, SDK and engine inputs. Pass paths as individual arguments without shell evaluation, preserving Unicode and spaces.

Resolve paths against the invocation directory. Require an existing writable parent. Reject roots, home, overlap in either direction with engine or scratch trees, symlink or junction destinations and redirects within managed paths. Check existing ancestors after canonicalization. Create accepts only absent or empty targets including hidden entries. Maintenance requires a recognized project and valid records. Preflight before destination writes. No project Git operations.

NAME is the executable stem and initial title, 1–64 ASCII characters matching `[A-Za-z][A-Za-z0-9_-]*`. Reject Windows device names and collisions with Composer, bg2e and CMake reserved targets case-insensitively. ID is a stable reverse DNS identifier of at most 240 characters with at least two dot-separated lowercase ASCII labels, each 1–63 characters starting with a letter, ending alphanumeric and containing only letters, digits and internal hyphens. Use ID for Player and ID.plugin for the required module.

## Records

UTF-8 JSON. Root application.json is project-owned. Format is independent of all release numbers. Reject unsupported formats, missing keys, duplicates, invalid types and unsafe names.

```json
{"format":1,"product":{"name":"Orbit","title":"Orbit","id":"org.example.orbit","version":"1.0.0","icon":"player"}}
```

sdk/version.json is the unmodified engine version.json. Validate with Versions.cmake. Native build-info.json embeds this exact structure under versions. Extract the object before comparison, never pass the enclosing manifest to the strict reader. Example development records follow.

```json
{"engine":{"major":4,"minor":0,"patch":0},"sdk":{"major":0,"minor":1,"patch":0},"plugins":{"major":1,"minor":0,"patch":0}}
```

```json
{
  "versions":{"engine":{"major":4,"minor":0,"patch":0},"sdk":{"major":0,"minor":1,"patch":0},"plugins":{"major":1,"minor":0,"patch":0}},
  "commit":null,"os":"macos","architecture":"arm64","configuration":"Debug",
  "compiler":{"id":"AppleClang","version":"21.0.0"},
  "runtime":"libc++","deploymentTarget":"26.0"
}
```

Commit is a full engine Git object ID or null. Use actual CMake compiler ID and version, runtime profile and macOS deployment target (null elsewhere). Use linux with Ninja, macos with Xcode (also Ninja for generated development projects) and windows with Visual Studio 17 2022 x64. Normalize AMD64/x86_64 to x86_64 and aarch64/arm64 to arm64. Reject unsupported or multiple architectures. Require exact agreement with sdk/platforms/<os>_<architecture>_<configuration> and the selected toolchain. Check headers, profile, libraries, dependencies and paired shaders before import. Keep ABI and loader checks independent of release comparison.

## Ownership and outcomes

Create seeds the phase layout. Only sdk/, licenses/, cmake/sdk/ and selected apps/composer/ and apps/player/ are refreshable. Other files including project entry points, overrides, product metadata, scripts, packaging, .gitignore, plugin, shared, editor and content belong to the developer. Keep pristine relative host trees in sdk/baseline/{composer,player}. Compare all entries including additions, removals and changed bytes. Preserve excluded baselines. If a selected baseline is unavailable, stage an incoming comparison outside the project, report its path and refuse replacement.

| Input | Result |
|---|---|
| New or empty | Create initializes both hosts and selected units. Maintenance rejects. |
| Nonempty unknown layout, unsupported format, malformed common record | Reject before build. Never adopt or overwrite. |
| Matching records, native tree absent, empty or populated | Both modes work. Different commits alone are accepted. |
| Any release difference including a single patch | Add platform rejects before build with expected and actual versions and Update guidance. Update allows release changes. |
| Stale or partially copied native unit | Reject import and packaging. Add platform can replace the selected unit, preserving all others. Update replaces the entire native tree even on the same release. |
| Update without switches / keep Composer / keep Player / keep both | Refresh both / Player only / Composer only / neither. Report retained host compatibility responsibility. |
| Selected host customized, renamed or deleted | List conflicts by relative path, stop without prompting. Resolve manually or exclude that host. |
| Add platform with either or both keep switches | Reject. Without switches replace only selected native units, leaving common files and both hosts intact. |

Exit 0 on success, 2 for arguments, 3 for layout or input errors, 4 for release mismatch, 5 for host conflicts, 6 for build or staging errors, 7 for publication failure and 8 for incomplete recovery. Write diagnostic paths and causes to stderr. Serialize writers. Stage both configurations before publication. Recheck inputs before committing. Use same-volume renames and a recovery journal. Back up replaced paths, publish the common version last on Update, then discard backups. On failure unwind in reverse including previously absent directories. After interruption recover before retrying or retain backups and report recovery paths if unsafe. Never delete unrelated files. Report installed units and remind Update users to restore other platforms with matching units or Add platform.

## Internal export boundary

In a CMake 3.23+ script include scripts/sdk/Export.cmake and call
`export_sdk("${stage}" "${sdk}" "${configuration}")` after command preflight.
Use a new absolute child path in an exclusively owned temporary directory
outside the engine and project. Pass the absolute Vulkan SDK root and an
empty configuration for both builds. Run the exporter in a child process
so the front end can translate fatal errors to exit 6. The caller owns
cleanup of its scratch parent including any interrupted builds. Never pass
the user's destination as stage. Add platform publishes only native units.

Build releases from clean, immutable sources. Local edits are allowed for
development. A commit identifies HEAD only and cannot reproduce local edits.
The exporter checks HEAD when available and compares input paths, sizes and
modification times during export. This guard cannot detect edits that preserve
all three attributes. Keep inputs stable throughout project creation.

The private native-<configuration>.cmake records target file paths resolved
by the generator. Only staged artifacts travel with the project. Preserve
share/vulkan under each macOS unit so the ICD can find ../../../lib. Use
the native include directory before sdk/include. Run
`cmake -P scripts/sdk/TestPayload.cmake` from the engine root for file
presence checks independent of native compilation.

## Creating an application

From the engine root use one of the following commands. The parent of the
destination must exist. Both commands start native builds. Omit the
configuration option to export both Debug and Release.

```bash
./scripts/create_application_project.sh --destination "$HOME/Orbit Demo" \
    --name Orbit --id org.example.orbit --configuration Debug
```

```powershell
.\scripts\create_application_project.ps1 -Destination "$HOME\Orbit Demo" `
    -Name Orbit -Id org.example.orbit -Configuration Debug
```

Set VULKAN_SDK or append --vulkan-sdk PATH or -VulkanSdk PATH.
Use the README in the generated project for IDE setup. See the [combined trial](../../../scripts/APPLICATION_SDK.md) for all three commands and recovery instructions.

Run `cmake -P scripts/sdk/TestProject.cmake` for source-only assembly and
relocation checks without invoking a compiler or configuring a project.

## Native import and runtime verification

The generated cmake/sdk/ValidateUnit.cmake accepts sdk, slot, compiler_id,
compiler_version, runtime and deployment_target as script-mode inputs.
Run validate_sdk before packaging from a configured Release preset, then
recheck the same unit before staging. Package only required product files.
Exclude development .bg2e-*.txt records. They track deployed file contents
for stale cleanup only and never participate in release admission.

Run `cmake -P scripts/sdk/TestImport.cmake` for script-mode import and
deployment checks. With existing macOS products from the matching Vulkan
SDK, use `cmake -DVULKAN_SDK=/path/to/sdk -P scripts/sdk/TestMacRuntime.cmake`
to compare runtime paths with both existing application bundles. This check
uses the engine SDL2 finder and does not compile, install or sign binaries.

## Startup scenes

Only Create copies scripts/templates/application/content/scene. Never create,
replace or repair that tree during Update or Add platform. Ship a sunlit
environment and physics domain with a 50 by 50 floor, centered first-person
player, enabled camera and red dynamic cube. Keep the module free of examples.

Edit content/scene/scene-config.json manually. Both defaultEditScene and
defaultSimulationScene initially name default/default.json by the stem
"default". Resolve searchPath relative to the configuration file. A host
build writes only the rebased config beside executables or bundles. Both
hosts use the [Scene API](../../../doc/api/scene/Scene.md#startup-scenes).
Without a selection Composer keeps its new document and Player opens a picker.

Release requires a simulation scene inside content/scene. Copy physical
scene folders under scene/ and write the rebased config at the Windows
product root, macOS Contents or Linux usr. Verify the configured simulation
scene through the packaged Player before publication.

## Release staging boundary

The generated cmake/sdk/BuildRelease.cmake driver accepts an absolute empty
work directory and VULKAN_SDK. Native front ends own that private directory,
its cleanup, the final archive and no-overwrite publication. Keep the work
tree outside the content and SDK inputs. The driver validates metadata and
startup input, configures a dedicated Release build with BG2E_PACKAGE_PLAYER
and builds bg2e_player. The normal target dependencies supply the module.
The generated release-Release.cmake records target paths and compiler
settings for staging only. Revalidate the selected unit after the build.

Each platform writer receives the product destination under work. Use
release_content for physical scene, resource and notice trees, release_report
for build-info.json and check_release_player on the staged executable.
The package check requires exactly one loadable module with the product ID
plus .plugin, physical scene references and a configured camera. Registered
custom components can have opaque resource schemas. Their warnings remain
visible and the complete scene directory is retained. The check does not
exercise GPU loading or simulation. Stage before signing and verify the
extracted artifact independently.

On Windows the writer scans the executable, engine and module together
using dumpbin. It copies non-system runtime DLLs to the product root and
rescans using the packaged directory. The private Player check runs with
a system-only PATH. The PowerShell entry point publishes an unsigned ZIP
only after validation. Run `cmake -P scripts/sdk/TestRelease.cmake` for
source-only fixture checks.

On macOS the Bash entry point passes BG2E_PACKAGE_IDENTITY to the private
driver. MacOSRelease.cmake stages only the Player, application module,
runtime libraries, MoltenVK ICD, metadata, notices and physical content.
Check all Mach-O slices and require the native SDK architecture. Sign nested
code before the app when requested. Verify individual signatures and the
whole bundle before and after ZIP extraction. Run the package check on the
extracted Player before publication. Inspect an existing generated build
without launching it with `cmake -Droot=/path/to/project -Dslot=macos_arm64_Debug -P scripts/sdk/TestMacRelease.cmake`.

On Linux the project owns the pinned tool installer and scripts/linuxdeploy/.
The SDK supplies PackageAppImage.sh, LinuxRelease.cmake and DeployAppImage.sh.
Use Ninja and a native Release unit. Pass the module to linuxdeploy as an
explicit library before relocating it to usr/bin/plugins. Resolve the engine
from usr/lib through $ORIGIN/../lib for the Player and $ORIGIN/../../lib for
the module. Check the extracted ELF dependencies with no LD_LIBRARY_PATH,
then run the direct Player and AppRun checks against read-only resources.
Only publish the image after both succeed.
