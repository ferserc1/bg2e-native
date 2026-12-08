# 03. Persistent edits and resource analysis

Add reusable editing and resource management alongside the existing [library I/O](../../lib/include/bg2e/db/library.hpp). Keep `bg2e::db` responsible for file operations and `bg2e::lib` responsible for catalog state.

## Persistent editing

A proposed `LibraryEditSession` opens a catalog and exposes operations to create groups and materials, update common fields and metadata, add model files, and remove entries. Match ownership and reporting to existing load/save APIs. Persist each confirmed operation before publishing it to the UI. Retain the last persisted catalog if writing fails. Reuse the current staged resource publication path as far as the required folder layout allows.

- A confirmed edit persists immediately. Metadata is one operation containing the complete value returned by the JSON editor.
- Only delete empty groups. A sibling multi-selection may contain several removable entries. Report every selected nonempty group and let the user confirm deletion of the eligible subset. All deletion confirmations explain that the operation cannot be undone. Removing catalog entries leaves their files on disk.
- Add a BG2 from the current scene or from a multiselect file dialog. The scene exporter supplies a BG2 and its dependencies to the same import flow. Use the drawable name, falling back to its node name. For file imports and recovered files, use the filename stem. Derive the ID by uppercasing and replacing whitespace with underscores. Duplicate IDs and UUIDs do not block editing.
- Copy new models and their dependencies into individual subdirectories named for the model. Check collisions across the shared resource directory and within the proposed batch using filesystem semantics. An individual collision cancels that import. For a batch, list all collisions and ask whether to import the remaining entries. Stage copies before publishing the JSON and clean up operation-owned files if publication fails. Keep existing files intact.
- Recover a model by creating a catalog entry that points to its existing path. Do not copy it or apply the ordinary destination-folder collision check. Do not support model replacement or export from a drawable instance.

## Resource manager

Use [SceneResourceManager](../../lib/include/bg2e/db/SceneResourceManager.hpp) as the API reference. Proposed names are `LibraryResourceAnalysis`, `LibraryCleanupPlan`, `LibraryCleanupResult`, and `LibraryResourceManager`. Use the sequence `analyze(libraryPath)`, `createCleanupPlan(analysis, selectedFiles)`, and `executeCleanup(plan)`. Keep the plan opaque and limited to the reviewed selection. Return per-file deletion results, following the scene manager's pattern. The recovery operation delegates the catalog write to the edit session.

- Share dependency inspection with the scene analyzer where formats overlap. Account for model files, icon files, modifier textures, and model sidecars such as textures. Treat files as used while any direct or indirect reference remains. Keep metadata opaque for resource analysis.
- Report relative paths for all entries, including missing references. Inspection failures become warnings and allow analysis and review to continue. Do not crash or require a special warning override. Delete only the files chosen and confirmed by the user.
- The application blocks catalog edits while the analyzer modal is open. Refresh the analysis after recovery or deletion. Once a recovered BG2 references its existing files, remove those files from the unused list.
- Document the exclusive editor assumption. External processes must not modify an open library or its resource directory. Cross-process change detection is outside this iteration.

Automate mixed batch collisions, failed publication, removal without file deletion, shared dependencies, missing references, warnings from damaged models, recovery, and explicit cleanup selection. Register new automated tests in CTest.
