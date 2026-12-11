# Library UI implementation progress

## Current state

Implementation steps 01–07 are complete. Composer exposes a read-only catalog in Scene and an editable Library workspace. The user confirmed that the interactive Composer checks passed.

| Step | Status |
| --- | --- |
| 01. Catalog editing | Complete |
| 02. Material modifier editing | Complete |
| 03. Persistent edits and resource analysis | Complete |
| 04. Modal and JSON editor | Complete |
| 05. Reusable library widgets | Complete |
| 06. Composer commands | Complete |
| 07. Composer workspaces | Complete |

## Resume here

The implementation order and user verification are complete.

## Implementation log

### Step 01

- `lib/include/bg2e/lib/Library.hpp` and `lib/src/bg2e/lib/Library.cpp` add `Node::setUuid(std::string)`, following `setId`. Nonempty edits are stored verbatim and an empty edit generates a fresh UUID, consistent with the loader's treatment of an empty UUID.
- `Node::handle()` and `NodeHandle::get()` use the existing stable node address and a weak lifetime token. A handle survives identifier edits and insertion around the node. Removing a node invalidates previously issued handles for its subtree, even if the caller retains ownership or reinserts it. Destroying the catalog invalidates its remaining handles.
- `lib/src/bg2e/db/library.cpp` loads supplied UUIDs through the setter. The existing serializer, duplicate warnings, and lookups retain their behavior.
- `tests/db/library/src/main.cpp` extends the registered `library_round_trip` test with duplicate edit targets, UUID persistence, and invalidation on removal and destruction. `doc/libraries/specification.md` records the SDK behavior.
- `cmake --build build-tests --config Debug --target test_library` succeeded. The initial sandboxed attempt could not write to Xcode's user cache. The same command succeeded with approved access.
- `ctest --test-dir build-tests -C Debug -R '^library_round_trip$' --output-on-failure` passed (1/1). `git diff --check` passed.

### Step 02

- `lib/include/bg2e/utils/MaterialModifierDraft.hpp` adds `utils::MaterialModifierDraft`. Construction follows the existing modifier naming and forms an editable snapshot from default values, effective attributes, or an existing modifier. Controls can inspect `fields()`, update values with `setValue()`, toggle presence with `setIncluded()`, and publish a regular patch with `modifier()`.
- `lib/src/bg2e/utils/MaterialModifier.cpp` uses one field list for parsing, serialization, application, capture and control metadata. `lib/src/bg2e/lib/Library.cpp` uses that metadata to identify texture references. Existing patch application and the library file format retain their contracts.
- Capturing attributes excludes the source, UV set, scale, and channel of baked indirect textures. Ordinary AO remains available. A draft can hold an included empty texture path, which contributes no texture source assignment. Drafts created from an existing modifier retain its base path.
- `lib/include/bg2e/utils/MaterialModifier.hpp` grants draft access to the parsed snapshot, `lib/include/bg2e/utils/all.hpp` exposes the utility, and `doc/api/utils/MaterialModifier.md` describes its behavior. `tests/db/library/src/main.cpp` extends the existing CTest with explicit zero and false, independent inclusion, attribute capture, baked AO and GI omission, and shared texture persistence.
- `cmake --build build-tests --config Debug --target test_library > /tmp/bg2e-step02-build.log 2>&1` succeeded with approved Xcode cache access after the sandboxed attempt failed to write the module session file.
- `ctest --test-dir build-tests -C Debug -R '^library_round_trip$' --output-on-failure` passed (1/1). `git diff --check` passed.

### Step 03

- `lib/include/bg2e/db/LibraryEditSession.hpp` and `lib/src/bg2e/db/LibraryEditSession.cpp` add synchronous edits using the existing node handles. Creation, common fields and metadata, modifier updates, removals, BG2 import, and recovery all use the same staged save. Failed edits restore the prior node values and order. The host uses `reviewRemoval()` to report nonempty groups and confirms the eligible subset before calling `removeNodes()`.
- The import plan checks destination folders using the destination filesystem. Every member of a colliding batch group is reported. The accepted subset is copied with dependencies before publishing the catalog, and failure removes operation-owned folders. A scene export enters the same flow as a staged BG2 with a host-supplied name. Recovery links an existing BG2 and its local dependencies directly.
- `lib/include/bg2e/db/LibraryResourceManager.hpp` and `lib/src/bg2e/db/LibraryResourceManager.cpp` provide `analyze`, `createCleanupPlan`, and `executeCleanup` with relative paths. Compared with `SceneResourceManager`, the library plan is restricted to the explicit selection, warnings need no override, and there is no cross-process fingerprint snapshot. Execution reanalyzes the selection under the exclusive editor assumption.
- `lib/src/bg2e/db/ModelDependencies.hpp` and `lib/src/bg2e/db/ModelDependencies.cpp` share BG2, OBJ, and glTF dependency inspection with `SceneResourceManager.cpp`. `lib/src/bg2e/db/LibraryStorage.hpp` and `lib/src/bg2e/db/library.cpp` share model staging and atomically publish JSON before synchronizing node values. `lib/include/bg2e/lib/Library.hpp` adds private access for transactional removal and synchronization. `lib/include/bg2e/db/all.hpp` exposes the new APIs, and `doc/libraries/specification.md` records their behavior.
- `tests/db/library/src/main.cpp` extends the registered `library_round_trip` test with confirmed edits, filesystem-aware mixed batch collisions, failed staging and publication, nonempty group review, retained files, shared and missing sidecars, damaged model warnings, recovery, and explicit cleanup selection.
- `cmake -S . -B build-tests -G Xcode` regenerated the test project to include the new SDK sources. `cmake --build build-tests --config Debug --target test_library db_scene_resources > /tmp/bg2e-step03-build.log 2>&1` succeeded.
- `ctest --test-dir build-tests -C Debug -R '^(library_round_trip|db_scene_resources)$' --output-on-failure` passed (2/2). `git diff --check` passed.

### Step 04

- `lib/include/bg2e/ui/ModalDialog.hpp` and `lib/src/bg2e/ui/ModalDialog.cpp` add a native modal wrapper following `Window`'s title, size, open, close, and draw conventions. The modal is centered and dims the viewport. Busy mode disables its controls and dismissal. `lib/src/bg2e/app/MainLoop.cpp` suppresses scene input, file drops, and shortcut dispatch while a native modal is visible, including pending key releases from the modal.
- `lib/include/bg2e/ui/JsonValueEditor.hpp` exposes the popup editor and a UI-independent `JsonValueDraft`. The latter uses object keys and array indices for paths and deep-copies both inputs and exported snapshots. `lib/src/bg2e/ui/JsonValueDraft.cpp` validates cycles, finite numbers, and the engine parser's 128-level nesting limit.
- `lib/src/bg2e/ui/JsonValueEditor.cpp` draws type changes, scalar values, member keys, nested objects and arrays, and insertion and removal controls. Strings and keys use JSON escapes so control characters can be edited. Duplicate keys and invalid text block submission until corrected or reverted. Save calls a synchronous host callback with a detached value. An exception leaves the draft in place and shows an error. Cancel, Escape, and the close button discard the draft.
- `lib/include/bg2e/ui/all.hpp` exposes both widgets. `tests/ui/json_value_draft/main.cpp` covers root types, nested structural operations, draft and snapshot isolation, and invalid input. `tests/CTestSuite.cmake` registers `ui_json_value_draft`.
- `cmake -S . -B build-tests -G Xcode` regenerated the project. `cmake --build build-tests --config Debug --target ui_json_value_draft app_workspace_shortcuts > /tmp/bg2e-step04-build.log 2>&1` succeeded.
- `ctest --test-dir build-tests -C Debug -R '^(ui_json_value_draft|app_workspace_shortcuts|library_round_trip|db_scene_resources)$' --output-on-failure` passed (4/4). `git diff --check` passed.

### Step 05

- `lib/include/bg2e/ui/LibraryWidgets.hpp` and `lib/include/bg2e/ui/all.hpp` expose the reusable widgets. `lib/src/bg2e/ui/LibraryBrowser.cpp` uses selectable rows and retained catalog ownership, with group navigation, sibling-only selection, configurable hidden visibility, global search across hidden entries, authored and default icons, and missing-resource markers. The open event supplies the selected file. Model and material events supply borrowed typed nodes.
- `lib/src/bg2e/ui/LibraryEditor.cpp` exposes separate browser, common-property, material, and dialog surfaces. Apply confirms and immediately persists property and material drafts. The metadata dialog submits a complete JSON value through the session. Model import uses the new multiselect operation in `lib/include/bg2e/app/FileDialog.hpp` and `lib/src/bg2e/app/FileDialog.cpp`. Collision and nonempty-group reviews precede the confirmed catalog edit. The host can hand off a staged scene export and retain its lifetime through the collision dialog.
- `lib/src/bg2e/ui/LibraryMaterialEditor.cpp` exposes inclusion flags, ordinary PBR controls and a picker for images already in the resource directory. The host capture callback returns effective material attributes when a selected submesh is available. The private `MaterialControls.hpp` shares UV, channel, scale, and normalized scalar controls with `DrawMaterialEditor.cpp`. `TextInput.hpp` shares dynamic text input with `JsonValueEditor.cpp`; `LibraryWidgetControls.hpp` provides library row labels.
- `lib/src/bg2e/ui/LibraryResourcesDialog.cpp` uses a busy modal while scanning and lists relative paths, inspection warnings, and selectable unused files. BG2 recovery uses the bound group or root. Recovery and confirmed cleanup refresh the open dialog.
- `tests/ui/library_widgets/main.cpp` tests hidden search, group navigation, selection with duplicate identifiers, selection after node removal, and material initialization. `tests/CTestSuite.cmake` registers `ui_library_widgets`.
- `cmake -S . -B build-tests -G Xcode` regenerated the test project. `cmake --build build-tests --config Debug --target ui_library_widgets test_library ui_json_value_draft > /tmp/bg2e-step05-build.log 2>&1` succeeded.
- `ctest --test-dir build-tests -C Debug -R '^(ui_library_widgets|ui_json_value_draft|app_workspace_shortcuts|library_round_trip|db_scene_resources)$' --output-on-failure` passed (5/5). `git diff --check` passed.

### Step 06

- `apps/bg2e_composer/src/command/library/OpenLibrary.hpp` and `OpenLibrary.cpp` add `LibraryBrowserState` and the undoable `OpenLibrary` command. It retains both catalogs and captures their group bookmarks when leaving each view. Bookmarks use existing node handles so edited identifiers do not affect replay, and removed groups fall back to the root. The command records no scene document impact.
- `apps/bg2e_composer/src/LibraryCommands.cpp` and `AppDelegate.hpp` route Scene library requests through the dispatcher, prepared importer, and material queue. `workspaces/scene/SceneWorkspace.hpp` and `SceneWorkspace.cpp` own the read-only browser state and connect its events. The panel and menu wiring remain part of step 07.
- `apps/bg2e_composer/src/ImportRequest.hpp` and `ImportActions.cpp` label the prepared branch insertion as **Insert Library Model** and reuse the retained `EditNodes` and `ApplyImport` replay. `EditorActions.cpp` and `command/material/MaterialCommands.{hpp,cpp}` route **Apply Library Material** through the existing mixed-target material edit path with a history label. Its mementos retain native material states and texture resources.
- `tests/draw/composer_library/open_library.cpp` covers first-open undo, catalog and group restoration, deleted bookmarks, and document dirty state. `tests/draw/composer_library/replay.cpp` exercises realized model replay without its BG2 and texture files and mixed owner/instance material replay without its catalog or textures. `tests/CTestSuite.cmake` registers both tests.
- `cmake -S . -B build-tests -G Xcode` regenerated the project. `cmake --build build-tests --config Debug --target composer_open_library composer_library_replay > /tmp/bg2e-step06-build.log 2>&1` and the final incremental `cmake --build build-tests --config Debug --target composer_library_replay > /tmp/bg2e-step06-replay-build.log 2>&1` succeeded.
- `ctest --test-dir build-tests -C Debug -R '^(composer_open_library|composer_library_replay)$' --output-on-failure` initially passed the CPU probe but could not see a Metal device in the sandbox. Approved access exposed the Apple M4 Max. The offscreen fixture then passed after separating instance initialization from model replay and preparing its selection component.
- `ctest --test-dir build-tests -C Debug -R '^(composer_open_library|composer_library_replay|ui_library_widgets|library_round_trip|app_command_memento)$' --output-on-failure` passed (5/5) with approved Metal access. `git diff --check` passed.

### Step 07

- `apps/bg2e_composer/src/EditorUi.{hpp,cpp}`, `workspaces/common/WorkspaceSlots.hpp`, and `workspaces/library/LibraryWorkspace.{hpp,cpp}` register and draw the Library workspace over the current scene. Its editable catalog sits below the viewport, properties sit on the left, and the modifier panel appears on the right for a material selection. Scene uses the read-only browser in its optional bottom panel. Volume retains its previous layout.
- `apps/bg2e_composer/src/actions/File.cpp` and `actions/Window.cpp` register the scoped Library actions, workspace switch, and Scene panel toggle. Window is the last menu and About is its final entry. The existing Undo and Redo actions retain their Scene and Volume masks.
- `apps/bg2e_composer/src/WorkspaceTransitions.cpp`, `command/Dispatcher.{hpp,cpp}`, `AppDelegate.{hpp,cpp}`, `SceneCommands.cpp`, and `CommandDispatch.cpp` preserve both scene history stacks across Library switches. Library viewport picks supply the active source without creating history entries or enabling transform edits. Volume retains its existing transition policy.
- The Library workspace captures the first selected submesh's effective material and stages drawable-owner exports at the renderer resource boundary. Model entries use the drawable name, falling back to the node name. The staged BG2 uses a fixed filename inside the per-model folder, and the staging directory remains live through import collision review. Selecting an instance reports that export requires its source drawable.
- `lib/include/bg2e/ui/LibraryWidgets.hpp` and `lib/src/bg2e/ui/LibraryEditor.cpp` expose the active-dialog state for safe switching. `lib/src/bg2e/ui/Workspace.cpp` bounds panel sizing on compact viewports. `doc/apps/draw_composer.md` documents the workspace and controls.
- `tests/app/workspace_transition/main.cpp` now verifies preservation of both history stacks, actual Composer shortcut registration, and compact panel layout. `tests/draw/composer_library/replay.cpp` verifies that the scene exporter feeds the library import flow with the expected name, ID, and texture dependency without adding a scene command.
- `cmake -S . -B build-tests -G Xcode` regenerated the project. `cmake --build build-tests --config Debug --target app_workspace_transition app_workspace_shortcuts composer_open_library composer_library_replay > /tmp/bg2e-step07-build.log 2>&1` succeeded. The final incremental builds were `cmake --build build-tests --config Debug --target app_workspace_transition > /tmp/bg2e-step07-probe-build.log 2>&1` and `cmake --build build-tests --config Debug --target composer_library_replay > /tmp/bg2e-step07-replay-build.log 2>&1`. The workspace probe initializes an app loop and the UI preferences scope without starting a window.
- `ctest --test-dir build-tests -C Debug -R '^(app_workspace_transition|app_workspace_shortcuts|app_command_memento|composer_open_library|composer_library_replay|ui_library_widgets|ui_json_value_draft|library_round_trip|db_scene_resources)$' --output-on-failure` passed (9/9) with approved Metal access. `git diff --check` passed.

## User verification

The user confirmed that all requested interactive checks were correct. This
completes the [Composer checklist](07-composer-workspaces.md#user-verification-in-composer)
and the modal and JSON editor verification.

The initial default-catalog follow-up made Composer open `library.json` beside the
executable at startup. Scene and Library share the active edit session, and
closing an alternate catalog returns to the default. The
`composer_open_library` probe now covers creation, reopening, shared edits, and
the default fallback. Only source checks have been run for this follow-up.

Composer now opens `<documents>/bg2e Composer/libraries/default.json` by default.
See the [Composer guide](../../doc/apps/draw_composer.md) for the current
location, resource directory, and title bar behavior.
