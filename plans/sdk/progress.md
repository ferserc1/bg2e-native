# SDK implementation progress

**Status** Phase 1 validated by the user. Composer API approved. Version freeze in force.

**Next step** [Scripts step 01](scripts/step_01.md). Compare the existing standalone and packaging scripts and specify the CLI, manifests and ownership boundaries.

| Phase | State | Next boundary |
|---|---|---|
| Versioning | Validated by user | Platform coverage unspecified |
| Composer | Debug build and automated tests passed on macOS | [Native follow-up](composer/validation.md) |
| Scripts | Ready to start | [Step 01](scripts/step_01.md) |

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
