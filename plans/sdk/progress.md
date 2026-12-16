# SDK implementation progress

**Status** All three implementation phases complete as of 2026-12-16. Engine 4.0.0, SDK 1.0.0 and plugin API 1.1.0 confirmed in [version.json](../../version.json).

**Deferred verification** The developer will run [Windows and Linux acceptance checks](scripts/step_10.md#developer-validation) later. Clean-machine and signed macOS checks remain open. No implementation steps remain.

| Phase | State | Verification |
|---|---|---|
| Versioning | Complete | Validated by the developer |
| Composer | Complete | macOS Debug checks passed. [Native follow-up](composer/validation.md) |
| Scripts | Complete | macOS local builds and unsigned package verified. [Acceptance checklist](scripts/step_10.md) |

## Handoff log

- 2026-12-15. Revised the master plan and all seven Composer steps for application behavior, engine-owned reflected editing, startup-only plugin loading and five-entry history without byte accounting. Reviewed MainLoop, Dispatcher, CommandHistory, SceneRetention and ComponentCommands. Public signatures remain pending in Composer step 01. Planning only. All platform checks remain pending.

- 2026-12-15. Reviewed the public version API migration, the shared About defaults and the existing exact SDK loader check. Aligned platform admission with the three matching release versions. Updated planning documents only.
- Initial planning only. No source or CMake changes, builds, tests or native packaging runs. Phase 1 CMake edits are authorized for implementation. No subsequent phase CMake approval or build permission is inferred.
- Append dated entries following the [resume protocol](summary.md#resume-protocol). Keep the next step above current. Record pending checks here even after advancing to another step.

### 2026-12-16 — Phase 1 inventory

Confirmed 3.0.0, SDK 0.1.0, contract 1 and the sole About caller. The umbrella lacks version.hpp. The source fallback is plugin/BuildConfig.hpp and covers build options only. cmake/package_apps.cmake also installs the generated profile. The public Sdk.hpp requires an ABI ID increment for layout changes. The user approved the full query migration, engine 4.0.0 and bg2e-plugin-sdk-3. Preserve the SDK string macro, unsigned contract macro, descriptor layout and loader checks. Old binary pairs across this boundary are unsupported. Phase 1 CMake edits are authorized. The architecture reference is architecture.md.

### 2026-12-16 — Phase 1 implementation

- Added version.json, cmake/Versions.cmake and VersionConfig.hpp.in. Updated root and lib CMakeLists.txt, cmake/plugins.cmake and package_apps.cmake, the create_standalone_project and update_libraries shell and PowerShell pairs, bg2e/all.hpp, version.hpp/.cpp, plugin/Sdk.hpp and ui/AboutWindow.hpp/.cpp. Updated AGENTS, README, cmake/PLUGINS, scripts/PACKAGING, architecture build_and_distribution, API index, plugin Sdk/CMake/reference/lifecycle/quick_start and UI reference.
- Engine 4.0.0, SDK 0.1.0, plugin API 1.0.0. The ABI ID rejects stale modules independently of SDK and contract checks. The legacy profile stores version.json under cmake. Phase 3 owns wiring the new Add platform command to bg2e_check_platform_versions with the project's sdk/version.json. That command does not exist yet.
- macOS source checks passed. CMake script mode read the release and compared identical and reordered records, rejected each of nine individual field mismatches with Update guidance, and rejected missing fields/groups, wrong types, negative, fractional, overflowing, duplicate, extra and malformed inputs. Git is outside both comparison inputs. Bash syntax and git diff --check passed. No remaining source calls to the old getter. PowerShell unavailable. Linux and Windows had source review only.
- Phase 1 outstanding on macOS, Linux and Windows when authorized: fresh/incremental configuration, version-only edits and unchanged header timestamps, Git fallback and commit-only changes, builds, exports, installed and standalone SDK consumers, runtime queries, About defaults/custom/reset in Composer and loader rejection of malformed descriptors and SDK, contract and ABI mismatches. No builds, project generation or packaging performed. Cross-version legacy binaries unsupported. Phase 3 must exercise actual platform admission separately.
- Resume with the local changes intact. Inspect git status, including untracked release files, and this log before the next step above. No later CMake or API approval is implied.

### 2026-12-16 — Composer step 01

- User validated phase 1 without specifying native coverage. Preserve all prior local work. User confirmed plugin-owned clone, serializeReferences and deserialize. Ask before any substantial departure from the plugin-only workflow.
- Added [migration map and public API proposal](composer/api_review.md) and updated this handoff. Traced registration, reflection, inspector, dispatch, history accounting, retention, structural and property edits, scene IO, simulation and optional tools. EditorTools.cpp is in workspaces/scene. The tutorial Rotation component intentionally skips persistence. onDrawComponent replaces standard rendering. These findings affect probe choice and tool placement.
- macOS source and document review only. No configuration, compilation or runtime checks on any platform. No engine, Composer, CMake or version edits in this step. Earlier verification details remain above.
- Resume at the approval boundary above. After approval proceed to [step 02](composer/step_02.md) with the approved scope and retain uncommitted phase 1 files.

### 2026-12-16 — Composer step 02 entry

User approved the reviewed signatures with a [version freeze](summary.md#version-freeze-during-implementation). Keep version.json unchanged until the end of all three phases. Final validation and production baseline is engine 4.0.0, SDK 1.0.0 and plugin API 1.1.0. Begin release increments only after validation and production deployment. Updated master, versioning, Composer review and step 02, and scripts step 10. The registrar and factory currently have no edit marker, and the reflection registry exposes no public owner lookup. Use private registry access to bind eligibility to the exact owned metadata. The widget resolver currently lives in UI source.

### 2026-12-16 — Composer step 02 implementation

- Implemented registerEditableComponent in plugin/ComponentRegistrar.hpp and .cpp, private ownership checks in reflection/Registry.hpp, scene/ComponentFactoryRegistry.hpp and EditingRegistration.hpp, and public scene/ComponentEditing.hpp, .cpp and scene/all.hpp. The marker belongs to the factory and references the original metadata weakly. Existing runtime-only registrations do not opt in. Extracted reflection/ResolveProperty.hpp from ui/ReflectionWidget.cpp and adjusted ui/ComponentInspector.cpp for additional C++ interfaces.
- Updated doc/api/plugin/ComponentRegistrar.md, the approved review and examples/tutorials/plugins README, plugin/RotationComponent.cpp and src/main.cpp. The host inspects Rotation through the SDK and includes positive and negative property probes. ReflectionSamples retains ordinary registration. No Composer command changes yet. Steps 04 and 05 must switch the existing guards and commands to this API together with the corresponding retention and replay work.
- macOS source review and static checks only. Verified the public include chain, the existing built-in type list, registration rollback/removal paths, shared resolver, frozen record and document links. No CMake or version edits. No compilation or execution on macOS, Linux or Windows. When authorized, reconfigure to pick up the globbed source, build the SDK and tutorial, run the tutorial probes, test duplicate and malformed registrations, owner removal and re-registration, stale nested paths and validation without graphics. Verify installed headers and exports on each platform.
- Keep all local changes, including untracked headers and sources. Resume at the next step above under the approved API and version freeze. The plugin continues to own clone, serializeReferences and deserialize.

### 2026-12-16 — Composer step 03 and test repair scheduling

- The user reported that Composer compiled after step 02 and some tests failed to compile. Failing targets, diagnostics and platform coverage are unknown. Added [step 08](composer/step_08.md) after step 07 to fix compilation and execution failures before phase 3. Updated the master and both phase indexes and the step 07 handoff. Preserve the version freeze.
- Added CommandHistory::entriesOnly and rejecting default estimates in lib/include/bg2e/app/Command{,Transaction,History}.hpp and lib/src/bg2e/app/Command{,History}.cpp. Existing byte-limited clients keep the ordinary constructor. Composer Dispatcher uses one five-command constant (1–10), with retirement based on execution boundary. Changed StageScene, SceneStructure, command/SceneRetention, SceneSettingsCommand, component, geometry, library, lighting, material and scene commands and workspaces/volume/VolumePublication.cpp. Kept validation, cache leases and GPU drains independent of estimates. Composer uses direct history transactions. Unrelated CommandQueue payload transport limits remain intact.
- Added entries-only coverage to tests/app/command_memento/main.cpp for five and three steps, cancellation, failure, no-op, branching, saved state, deferred release and zero estimate calls. Updated doc/api/app/CommandHistory.md and doc/architecture/command-memento notes.
- macOS source review and static checks only. Verified plan links, removal of Composer estimate calls, guarded engine accounting, retention ordering and git diff --check. No build, test execution, CMake or version edits in this step. Pending on macOS, Windows and Linux: run command_memento including ordinary byte-limited regressions, rebuild Composer with five and three entries and restore five, check long strings, selection preference, fault handling and geometry, texture, volume and subtree retirement at the graphics boundary. Carry native checks and the reported failures into step 08.
- Preserve the local worktree, including untracked files. Resume at the next step above. Avoid enabling plugin membership before the shared structural checks are in place.

### 2026-12-16 — Composer step 04 entry

Node::setChildLists already validates and atomically publishes placements. Node::setComponentsOrdered preserves equal-priority order and can throw after hooks, requiring compensation. Node::clone preserves builder restoration, detached identity and drawable cache context. No generic component reference remapper exists. Keep explicit scene selections and domain transfer effects with Composer, preserve the plugin clone contract and never rewrite arbitrary string settings as node references. Keep specialized resource and action guards separate from application membership eligibility.

### 2026-12-16 — Composer step 04 implementation

- Added engine factories and structural commands in ComponentEditing.hpp and StructuralEditing.cpp. Node cloning shares component clone checks. Composer SceneStructure, SceneRetention, ComponentCommands and StructureCommands delegate structural work while retaining stage leases, selection, tool refresh, camera and physics effects. Plugin authors still implement clone, serializeReferences and deserialize.
- The plugin tutorial uses detached factory creation and membership without Composer. Added composer_io schema cases for identity, order, independent nested clones, normalized removal, replacement, reparenting, cycles, insertion, stale replay and invalid descendants.
- Source checks only. Include the new source in the next generated build. Pending on macOS, Windows and Linux are mixed plugin tree edits through Composer, selection and camera restoration, hook failure recovery, import and native resource retirement. Carry build and execution checks into step 08. No CMake or version changes. Resume at step 05.

### 2026-12-16 — Composer step 05 entry

The user reported trying Composer and Player builds after step 04. Preserve specialized matrix, projection, orbit and resource handling. Use the existing inspector intent and document dispatch boundaries for the shared property transaction. Keep test repair in step 08.

### 2026-12-16 — Composer step 05 implementation

- Implemented the approved editProperty factory in scene/ComponentEditing.hpp and ComponentEditing.cpp. The engine owns before and normalized after values, validates attachment and path on replay and restores the preceding preview on failed writes. Composer command/component/ComponentCommands.cpp and .hpp adapt existing SceneCommands inspector intents and retain stage validation, refresh, compensation and specialized snapshots. CommandDispatch already guards generation and simulation. The generic transaction invokes reflected accessors only. TriggerComponent::setSettings validates and assigns authored settings.
- Updated doc/architecture/command-memento/composer-scene-and-components.md. Added plugin tutorial checks in examples/tutorials/plugins/src/main.cpp for clamping, a single drag entry, undo/redo and read-only rejection. Added string, boolean, stale target, removal/restoration, cancellation and invalid trigger preview probes in tests/draw/composer_io/schema.cpp.
- macOS source review only. Checked plan links, transaction wiring, source headers and whitespace. No builds, runtime tests, CMake edits or version changes in this step. Carry tutorial and schema execution, live inspector drags, selection and document switches, dirty state, specialized editors and simulation-only trigger events on macOS, Linux and Windows into step 08. Preserve all local and untracked changes and resume at the next step above.

### 2026-12-16 — Composer step 06 entry

The user confirmed common actions, five undo levels with oldest-entry eviction and redo in Composer. Node loading skips missing types and the resource exporter can publish partial graphs. Preserve permissive public IO and check actual serializer results inside the existing publication boundary for Composer. Keep simulation's evaluated renderable conversion. Use scene type names for diagnostics until generated hosts know the project module ID in scripts step 05.

### 2026-12-16 — Composer step 06 implementation

- StageScene checks nested records before opening or importing a document. The internal db/detail/EditableScene.hpp bridge and db/draw_resource_io.cpp validate the actual serialized records before publication. Missing factories, invalid records, thrown serializers and type mismatches stop the editable save. Public recovery APIs, runtime loading, file format and plugin persistence responsibilities are unchanged. Existing files identify component types, not provider IDs. Generated hosts check the required module ID in scripts step 05.
- EvaluatedSceneSnapshot and StageScene reuse the engine clone checks. Reviewed SimulationSession, SimulationLifecycle and physics/SimulationDelegate. Evaluated drawables keep their own preparation. The preview has its own graph, maps camera, player and environment, and is retired after restoring the authored scene. Component clone and persistence remain plugin-owned.
- AppDelegate, EditorUi, SceneWorkspace and SceneEditor integrate ProjectTools.hpp/.cpp and RegisterProjectTools.cpp. Registration defaults to empty. Submit is scoped to the callback. Dispatcher validates attachment, generation and simulation state on replay. The project-owned shared interface pattern is in doc/architecture/command-memento/composer-scene-and-components.md. A concrete cross-module tool and incremental rebuild checks belong to phase 3. Include the two new Composer source files when regenerating the build and export the internal editable scene header with Composer dependencies.
- macOS, existing Player binary only. A copy of assets/test-scene was rejected because its fileType is vwgl::scene. An unchanged copy of build-tests/workshop/workshop.json staged as scene/scene.json with its nine models has one root and two cameras. Player logged scene version 1.0.0 and MetalFX rendering and exited with status 0. Match the directory name to the JSON stem and include an enabled camera under the scene root. Do not infer new Composer behavior from this playback check.
- Added CPU preflight and GPU publication probes in tests/draw/composer_io/schema.cpp and gpu.hpp. Source checks passed for includes, registration order, inspector placement, Player isolation, plan links, fixture dependencies and whitespace. No compilation, CMake edits or version changes. Step 08 owns build/test repair and runtime validation on macOS, Linux and Windows, including save/reopen, preservation on failed saves, specialized editors, trigger enter/exit and simulation state/history isolation. Keep local and untracked files intact and resume at the next step above.

### 2026-12-16 — Composer step 07 entry

The user confirmed scene edits, starting simulation and restoring the scene afterwards in Composer. Platform, configuration, exact trigger events and post-stop history contents were not reported. The plugin tutorial still describes the former Rotation registration and raw factory attachment. Align it with the implemented host and keep phase 3 example results separate.

### 2026-12-16 — Composer step 07 documentation and validation handoff

- Published [Component editing](../../doc/api/scene/ComponentEditing.md) and linked it from the scene and plugin indexes, ComponentRegistrar and Composer guide. Corrected the tutorial's Rotation registration and attachment. The guide covers plugin-owned persistence and clone behavior, transaction recovery, simulation, restart, history depth and rebuild scope.
- Added [regression evidence and SDK requirements](composer/validation.md) and linked them from Composer steps 07–08 and scripts steps 02, 03 and 10. Recorded the user's scene edit, start and restore checks separately from unverified event and history isolation. Existing macOS Player playback does not validate the generated SDK.
- Documentation and static source checks only. No compilation, test execution, CMake or version edits. Preserve all local and untracked work. Resume with step 08 above. Obtain explicit compilation authorization per AGENTS.md before building. Keep phase 3 pending until the test failures are resolved.

### 2026-12-16 — Composer step 08 entry

The user authorized a complete build including all tests and noted possible pre-existing failures. Configured build-tests for Xcode Debug with BG2E_BUILD_TESTS and BG2E_BUILD_EXAMPLES enabled. macOS 27.2.1 arm64, Xcode 27.2, Apple Clang 21.0.0, CMake 4.2.0, Vulkan SDK 1.4.313.1. ALL_BUILD includes 231 targets. CTest lists 116 cases including the disabled interactive ui_key_and_mouse. LastTestsFailed.log dated 2026-12-12 already listed geobuild_volume_publication. The 16 standalone Python checks passed. Full native verification in progress.

### 2026-12-16 — Composer step 08 completed on macOS Debug

- Reproduced missing RigidBodyComponent and incomplete ColliderComponent in tests/physics/ComposerFixture.hpp while building geobuild_volume_publication. Added both direct includes. The earlier runtime failure recorded for that target did not recur. Its cause is unconfirmed.
- The first complete CTest run passed 114 of 115 enabled cases. composer_open_library rejected the first navigation command because the fixture still used a byte-limited history. Updated tests/draw/composer_library/open_library.cpp to use Dispatcher::history() like Composer. Kept all navigation, identity and dirty-state assertions. No changes to application or engine code, CMake files or versions in step 08.
- Rebuilt ALL_BUILD successfully including Composer, Player, examples, plugin and test targets. Focused CTest rerun passed 10/10 including fixture setup and cleanup. Full rerun passed 115/115 enabled tests, zero failures or capability skips. ui_key_and_mouse was compiled and disabled by configuration. The Debug tutorial registered both plugin components and completed its startup checks on Metal with exit 0. See [verification notes](composer/validation.md#macos-debug-results).
- No unresolved failures in this configuration. Release, Windows, Linux, manual interactions and the external project remain unverified. Keep local work including untracked files. Resume at the next step above and preserve the version freeze.

### 2026-12-16 — Scripts step 01

The user authorized CMake changes throughout phase 3. No new compilation authorization. Compared the seven existing scripts and documented the shared grammar, example records, ownership, failure recovery and decision matrix in [contract.md](scripts/contract.md), linked from the phase summary. Existing distribution metadata cannot serve as the SDK manifest. Versions.cmake requires a standalone triple record. Both generated headers belong to the native unit. Source review confirms bg2e depends on both paired shader trees. All native runs remain pending.

### 2026-12-16 — Scripts step 02 implementation

- Added scripts/sdk/{Export,NativeProducts,Payload,TestPayload}.cmake and a private export branch in root CMakeLists.txt. Existing builds still include apps. Added caller and source stability notes to the [contract](scripts/contract.md). No API or version edits.
- macOS script mode only. Assembled a temporary unit from existing bin/macos products with fixture toolchain metadata and Vulkan SDK 1.4.313.1. Checked stable source state, Unicode paths with spaces, release JSON, generated header/profile relocation and the ICD relative library path. Directory NO_REPLACE failed on macOS, so the exporter uses a private parent and rechecks absence before rename. The repeat passed. Removed temporary copies.
- TestPayload passed three synthetic layouts and 27 missing-file cases. Parsed all three contract examples and checked version agreement. No fresh configure, builds or native execution. Step 02 still owns fresh Debug and Release verification on all three platforms, generator-resolved paths, runtime completeness, changed inputs, toolchain failures and interruption recovery. Windows and Linux have fixture evidence only.
- Preserve all files including untracked scripts/sdk and contract.md. Continue at the step above. Phase 3 CMake permission remains in force. Obtain explicit build permission before native verification.

### 2026-12-16 — Scripts step 03 entry

Composer's ImportServer.cpp includes ../../third_party/cpp-httplib/httplib.h outside the requested src tree. Bundle this dependency with Composer and adapt its relative include so host refresh and the pristine baseline stay self-contained. The existing plugin helper checks one concrete include path at configure time. Use one configuration per preset and separate build trees even for multi-config generators.

### 2026-12-16 — Scripts step 03 implementation

- Added scripts/create_application_project.{sh,ps1}, scripts/sdk/{Create,Prepare,Project,Publish,ApplicationSdk,TestProject}.cmake, scripts/templates/application and creation examples in the contract. Extended Export.cmake to include the application helper and monitor host/template inputs. Create stages on the destination volume and rechecks the target before publication. POSIX uses directory rename. Windows temporarily moves an existing empty destination and restores it on failure.
- The generated project includes both host baselines, cpp-httplib with its license, a project-specific empty plugin, source-only placeholders and six presets. Initial import and deployment targets are in place for step 04. Each multi-config build tree selects one configuration so the plugin helper sees the matching concrete headers. Keep the existing standalone templates separate.
- On macOS, TestProject passed for source-only assembly, moved paths with spaces and Unicode, preset listing, host baselines, product and module IDs, absent and empty targets and protection of hidden files, populated targets and engine paths. Bash syntax, nine argument/preflight cases, TestPayload and git diff --check passed. PowerShell is unavailable. Its parameter spellings were checked through the shared parser only.
- No generator configuration, compilation or native execution. Step 02 fresh builds and step 03 end-to-end creator checks remain pending on each OS. Step 04 still owns complete validation, runtime assets, shaders, dependency deployment, stale file removal and build graph verification. Player runtime identity and content belong to step 05. No changes to public engine APIs or versions. Preserve untracked scripts and templates including the nested .gitignore.

### 2026-12-16 — Scripts step 04 entry

The shared plugin helper already deduplicates engine runtime writers by output directory and gives each macOS bundle its own writer. Its default staging script resolves dependencies from the build machine and does not deploy SDK resources. Export a project-specific implementation of that internal staging script in cmake/sdk, leaving the repository and standalone helper APIs intact. Both hosts already have deployment dependencies. Keep the step 03 one-configuration presets and map the selected imported configuration explicitly.

### 2026-12-16 — Scripts step 04 implementation

- Updated scripts/sdk/{ApplicationSdk,Create,Export,NativeProducts,Payload}.cmake, generated root CMakeLists.txt and README, and the shared contract. Added Toolchain, UnitFiles, ValidateUnit, VulkanRoot, StageFiles and the external project stage_engine_runtime script. Checks run at configure and via validate_sdk. Packaging in step 07 must reuse this check. Imports select one configuration per preset and preserve native include priority, ABI profile and MSVC runtime. One module serves both hosts. On macOS the other bundle refreshes on its next host build or via deploy_plugins.
- Reviewed cmake/{utils,standalone_utils,plugins,package_apps,FindSDL2}.cmake, scripts/package_macos.sh and existing Mach-O dependencies and RPATH. The user confirmed the existing Apple distribution scripts work on other Macs without development tools and with developer certificate signing. Preserve that workflow for step 08. No edits to those scripts or helpers. SDK staging preserves the relative Vulkan loader alias and includes every library referenced by the installed descriptors, including synchronization2 and screenshot on this SDK.
- macOS script-mode checks passed. TestPayload, TestProject, TestImport and TestMacRuntime cover source-only relocation, synthetic Linux, Windows and macOS imports, release and ABI mismatches, duplicate keys, flat runtime destinations, no-op timestamps and safe stale cleanup. The Mac check used the engine SDL2 finder with Vulkan SDK 1.4.313.1, existing bin/macos products and fixture metadata. Both the installer root and macOS subfolder worked. Staged twice per bundle and verified 520 reference paths and eight Vulkan descriptor resolutions per host. git diff --check passed.
- Native generation, clean builds, concurrent and incremental target checks, actual module loading, packaging, certificate verification and external machine tests for the generated SDK remain open. No compilation or signing was performed. Windows and Linux remain synthetic only. Preserve all untracked files and the version freeze. Follow the next step above.

### 2026-12-16 — Scripts steps 05 and 06 entry

The user will run combined generation and maintenance tests after both steps. No compilation or per-step generator runs requested. MainLoop discovers plugins after Application::init, so check the required ID at the beginning of Composer createScene and Player initScene. The Player already handles simulation start and camera validation. Keep these paths unchanged. Restrict changes to SDK tools and generated hosts.

### 2026-12-16 — Scripts step 05 implementation

- Added scripts/sdk/{AdaptHosts,Product,StageScene}.cmake and RequiredPlugin.hpp. Updated ApplicationSdk, Export, Project, StageFiles, stage_engine_runtime and the application templates. Generated Composer and Player check the loaded plugin ID before creating or reading scenes. An empty module remains valid. Existing camera checks and the single playback start, pause, resume and shutdown paths remain in place.
- Added live working scene links, a Windows junction path, protected one-way fallback and namespaced application resources. Product settings drive Player identity, preference key, title, errors, version and optional icons. Linux stages the PNG for later desktop packaging. No engine API edits. Native scene behavior, junctions, icons and host launches remain developer checks.

### 2026-12-16 — Scripts step 06 implementation and developer handoff

- Both update_application_project front ends share Command.cmake with Create. Added Update, Maintenance and InstallUpdate, adapted Prepare and Project, documented the combined trial in scripts/APPLICATION_SDK.md, scripts/PACKAGING.md and the contract. Maintenance checks layout, source and project records, host baselines and destination paths before building and before publication. Update replaces the entire platform set and publishes sdk/version.json last. Add platform replaces selected units only. A journal and same-volume backups protect rollback.
- macOS combined TestMaintenance.cmake used temporary data and synthetic libraries only. Checked generated host guards, preservation of authored files, absent platforms, adding a second configuration, version mismatch, host conflicts and all four Update host selections. Forced a failed rename and confirmed restoration. Bash syntax and git diff --check passed. No native generation commands, builds, packaging or PowerShell execution. Windows and Linux remain pending.
- The user requested a single testing milestone after step 06. All three commands are available for the developer to test together. Keep the approved phase 3 CMake scope, development versions, local changes and untracked templates including .gitignore. Record developer results separately from script-mode evidence. Resume at the next step above.

### 2026-12-16 — Developer trial, CLion Xcode configuration

- Corrected the step 03–04 assumption that a preset always limits a multi-config generator to one configuration. CLion supplied Xcode's default configuration list and no CMAKE_BUILD_TYPE. scripts/sdk/ApplicationSdk.cmake now intersects the generator list with installed Debug and Release directories, preserves the generator cache, and selects per-configuration library paths, ABI flags, headers and output directories. cmake/plugins.cmake checks the paired headers for every selected configuration. The single-config Ninja path remains explicit. Updated the application README template and scripts/APPLICATION_SDK.md.
- Applied both CMake helper fixes to the developer's orbit_demo SDK with permission. Repeated the supplied CLion CMake command with Xcode, the existing cache and Vulkan SDK 1.4.313.1/macOS. Configure and generate passed. Inspected the Xcode project for the Debug-only native library, include precedence and host outputs. No targets compiled. Combined Debug and Release, Windows and Linux remain pending. Continue the developer trial before packaging.

### 2026-12-16 — Developer trial, macOS Ninja support

The user requested Ninja for CLion development alongside Xcode. Updated scripts/sdk/ApplicationSdk.cmake, the generated CMakePresets.json and README, the application guide and phase contract. The two new macos-ninja presets use separate build trees. SDK export and distribution retain Xcode. Both generators use the same installed units and runtime output per configuration. Use Xcode for native dialog testing.

With permission, updated orbit_demo's matching importer and presets. CLion's bundled CMake and Ninja successfully configured and generated macos-ninja-debug with AppleClang 21.0.0.21000401 and Vulkan SDK 1.4.313.1. Verified the generated Ninja target list, include order and both bundle paths. The original Xcode cache remains separate. No application targets were built. Release and runtime behavior remain unverified.

### 2026-12-16 — Developer trial, Ninja plugin startup

- In orbit_demo both Ninja host dependency graphs already included module compilation and deployment. The original copies were identical. Comparing engineSdk and getPluginApi showed one difference, libc++ hardening 8 in the Xcode Debug engine and 2 in the Ninja module. The engine's Xcode compiler response file explicitly selects _LIBCPP_HARDENING_MODE_DEBUG.
- Updated scripts/sdk/ApplicationSdk.cmake and the installed orbit_demo copy. The imported bg2e target now propagates matching libc++ hardening to macOS Ninja Debug C++ consumers. No changes to loader checks, native ABI records or public APIs.
- The user authorized both host builds. CLion Ninja Debug rebuilt bg2e_player and bg2e_composer, compiling the module once and deploying identical copies without requesting deploy_plugins. Compared both deployed descriptors against their bundled engines. All ABI fields matched, including hardening 8. Both processes loaded their bundle's plugin. Orbit reached the folder picker with no saved scene and Composer rendered with MetalFX. No scene playback, Release or other platform testing in this check.

### 2026-12-16 — Scripts step 07 entry

The engine Distribution install rules include multiple applications and SDK headers. The application ZIP must build only the generated Player and its module. Development outputs also contain a live scene link and deployment records. Use a private Release output and copy authoritative content into a clean product tree. Reuse the engine SceneResourceManager and plugin session lifecycle for a validation mode in the packaged Player. Keep the existing engine distribution scripts unchanged.

### 2026-12-16 — Scripts step 07 implementation

- Added scripts/sdk/{Release,BuildRelease,WindowsRelease}.cmake, PackageCheck.hpp and PackageWindows.ps1. Updated AdaptHosts, ApplicationSdk and Export. Added the project-owned scripts/templates/application/scripts/package_windows.ps1 wrapper, template README, scripts/APPLICATION_SDK.md and the [shared staging contract](scripts/contract.md#release-staging-boundary). Existing applications can use the maintained entry point under cmake/sdk after Update with Player refresh. No changes to the engine distribution scripts or public APIs.
- The private Release tree skips development scene links. The writer copies physical content, named artifacts and license files, scans dependencies of Player, the engine and the module, then invokes the staged Player's package check before producing an unsigned versioned ZIP. The report carries product identity and native SDK provenance. Only generated application projects are affected. The developer's orbit_demo checkout was not modified.
- On macOS, TestRelease, TestImport and TestProject passed in script mode. Checked the staged source layout, resource exclusions, report, missing module, invalid or absent scene, symlink rejection, existing destination protection and synthetic SDK mismatches. git diff --check passed. No native build, packager, signing or application execution in this step.
- Step 07 retains native Windows acceptance. PowerShell, MSVC and Windows are unavailable here. Test actual module dependency failures, archive extraction on a clean Windows x64 system, scene and physics startup, pause and exit. Other native checks remain open. Preserve untracked helpers and templates and the version freeze. Continue at the step above.

### 2026-12-16 — Scripts step 08

- Added the generated macOS package wrapper and SDK writer using the shared Release preflight, Xcode, physical scene, bundle-relative runtime, optional nested signing and ZIP extraction check. No engine distribution, PlatformTools or orbit_demo changes.
- TestRelease and TestProject passed in script mode. TestMacRelease inspected the existing orbit_demo macos_arm64_Debug Player, module, engine and vendor libraries. Bash syntax checks and git diff --check passed. A synthetic CMake ZIP round trip preserved an executable bit and relative symlink.
- No native build, product packaging, signing or launch performed. Verify both unsigned and Developer ID Release archives on macOS, especially strict signature coverage of Contents/scene and Resources/plugins, startup without an adjacent scene or SDK, plugin discovery, playback and native dialogs. Report any signing-layout failure before considering PlatformTools changes. Windows acceptance and the version freeze remain open.

### 2026-12-16 — Scripts step 09

- Generated application projects now include the pinned Linux tool installer and an AppImage wrapper. The SDK stages physical resources, a desktop entry, icon, notices and scene. It deploys the module as an explicit ELF input, retains GL dispatch and GTK handling, relocates the module and checks the extracted image before publication. The optional portable archive is omitted. Existing engine packaging and orbit_demo remain unchanged.
- TestProject and TestRelease passed in script mode on macOS, including generated scripts, desktop identity, fallback icon, isolated native inputs, nested scene and resource layout. Bash syntax and git diff --check passed. No compiler, installer, native packaging or Player launch was run.
- Linux acceptance remains pending. Test the actual ELF paths and GTK integration, mounted and extracted images on a clean compatible system, X11 and Wayland, plugin behavior, auto-loaded scene, physics, user preferences and dialog fallback. Ubuntu 24.04 LTS is a proposed test baseline only. Windows and macOS native distribution checks remain pending. Preserve the version freeze and follow the build authorization rules for the validation project.

### 2026-12-16 — Startup scenes completed

- The developer requested a shared Scene lookup API and a new automatic Composer open. This supersedes the older fixed scene/scene.json lookup and development links. Scene::defaultEditScenePath() and Scene::defaultSimulationScenePath() use the first scene-config.json, a role-specific folder name and optional relative searchPath. Without a configured role Composer keeps its new document and Player uses the existing folder picker. PlatformTools remains available to other callers.
- Create alone seeds scripts/templates/application/content/scene, including the manual configuration and default/default.json with two BG2 models. The scene includes a sun, a physics domain, a centered first-person character and camera, a static 50 by 50 floor and a red dynamic cube. Maintenance preserves edits and deletions. No changes were made to orbit_demo.
- Development host builds deploy only a rebased configuration next to the executable or bundles. Release writers include the physical named scenes and a package-local configuration. The packaged Player check resolves the same simulation scene. Updated the phase contract, validation checklist, tutorial and remaining handoff plan. Keep the starter and select a separate validation scene for the examples.
- TestProject, TestMaintenance, TestImport, TestRelease and TestPayload passed in CMake script mode on macOS. Checked BG2 streams, material colors, bounds against colliders, camera and player references, and git diff --check. No compilation, native generator, packager or application launch. The repository has no skills.md. Consulted the current architecture and scene documentation and implementation.
- The starter now selects Editor Camera with OrbitCameraComponent for editing and retains the first-person camera for simulation. The developer confirmed all checks performed so far on this update passed. Platform coverage was unspecified. Native distribution acceptance remains tracked separately.
- Paused at the developer's request. Step 10 has not started.

### 2026-12-16 — Scripts step 10

- The developer authorized project generation and native engine compilation. Used Create with default configurations, Xcode, AppleClang 21.0.0.21000401 and Vulkan SDK 1.4.313.1/macOS. Xcode required execution outside the sandbox. The first Debug build succeeded but the input guard rejected concurrent documentation edits. Repeated Create with stable inputs. Debug and Release succeeded.
- Project `/private/tmp/bg2e-validation.uZiMzkuu/Validation` is temporary. Preserve this directory before cleanup. See VALIDATION.md there for commands, transfer, the incremental exercise and per-platform results. The sibling export.log records Create. The check.sh script runs from the engine root. Do not rerun prepare.py over authored changes.
- Added LightTrigger, ElevatorTrigger, Spinner, Targets and registration under plugin/src, shared/SpinControl.hpp, editor/RegisterProjectTools.cpp and content/scene/validation in the external project only. Both role keys select validation. The separate default folder is byte-identical to the starter. Check the Amber lamp, kinematic Lift and reversible Reverse spin command. Player recognition uses the starter node name Player.
- Updated README.md, AGENTS.md, scripts/PACKAGING.md, scripts/templates/application/README.md, cmake/PLUGINS.md, doc/api/plugin/Sdk.md, doc/architecture/build_and_distribution.md and doc/tutorials/bg2e_player/README.md. No changes to CMake files, engine APIs or the template plugin.
- After implementation, set version.json once to engine 4.0.0, SDK 1.0.0 and plugins 1.1.0 for acceptance. Keep these versions fixed. Earlier development units require Update. No publication authorized.
- Ran Update with default host and configuration choices on macOS arm64. Both builds succeeded (baseline.log). ValidateUnit passed for Debug and Release with libc++, deployment target 26.0 and the above toolchain. Verified installed headers, native libraries, role keys, 12 scene nodes, IDs, resources, reflected fields and registration (verified.log). Host trees match pristine baselines. All 19 authored file hashes survived Update. git diff --check passed.
- Developer checks remain pending in Debug and Release on macOS, Windows and Linux. No application or example compilation, launch, packaging, native transfer or clean-system validation performed. Regenerate Windows and Linux units on their respective systems. Keep legacy workflow regression checks and release review open. Resume at the action above.

### 2026-12-16 — Step 10 macOS validation

- Developer confirmed the Debug example after the UUID changes. Node IDs now survive reload and isolated simulation. Composer import regenerates IDs without rewriting component strings. Updated the external SDK and hosts, corrected both targets, separated plugin implementations into .cpp files and revised VALIDATION.md. Debug Ninja built both hosts and the plugin. Both deployed copies passed the headless trigger checks (uuid-update.log, uuid-app.log and trigger-check.cpp beside Validation).
- The developer authorized Release compilation, local testing and unsigned packaging. From Validation with VULKAN_SDK=$HOME/VulkanSDK/1.4.313.1/macOS ran `cmake --preset macos-release`, `cmake --build --preset macos-release --target bg2e_composer bg2e_player --parallel 10` and `bash scripts/package_macos.sh --vulkan-sdk "$VULKAN_SDK"`. Xcode arm64 passed. The first package check failed on an absent optional icon key. Updated scripts/sdk/MacOSRelease.cmake and the installed copy to accept omitted CFBundleIconFile only when no icon is expected. Extended scripts/sdk/TestMacRelease.cmake. Missing, empty and matching entries passed and an unexpected filename was rejected.
- Output `/private/tmp/bg2e-validation.uZiMzkuu/Validation/dist/Validation_1.0.0_macos_arm64.zip` (SHA-256 `8ce0225c9f2d48af361e3120bf3d72d5533a3868c965fd858c79eddea276ccc3`). Extracted independently under isolated-release. Player --bg2e-verify-package passed with SDK environment removed. The static dependency scanner warned on all three custom types. Loaded the packaged engine, module and scenes using release-check.cpp. The starter cube settled at 0.488 m from 2 m. Direct and Composer preview tests passed for light 0/30/0, lift 0.5/1.975/3.5 m, spinner motion and cross-module cast on Spinner only. See release-build.log, release-package.log, verify-extracted.log and release-check.log next to Validation. TestProject, TestImport, TestMaintenance, TestPayload, TestRelease, TestMacRelease and git diff --check passed.
- Preserve the temporary project and ZIP. No signing, notarization or public distribution. Headless checks on the development Mac do not establish clean-machine acceptance. Full interactive history, incremental rebuild and transfer trials, signed packaging, legacy regression review and Windows/Linux acceptance remain pending. Resume at the action above.

### 2026-12-16 — Implementation closed

- The developer closed the plan and deferred Windows and Linux testing. The existing version record already matched the requested versions.
- Added Scene::findTarget for UUID lookup and migrated both triggers in the external Validation project. Both macOS SDK configurations exported the method. The schema probe and Debug trigger tests passed in direct playback and Composer simulation.
- Added Deactivate all, Activate all and Invert to the mask selector after the last build. This UI change passed static checks only. The earlier unsigned ZIP predates the lookup API and mask controls. Rebuild before release verification.
