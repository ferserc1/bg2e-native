# 02 — Resolve package paths and read or write documents

Depends on [01](step_01.md). Inspect [scene paths](../../lib/src/bg2e/db/scene_path.cpp), [save dialogs](../../lib/src/bg2e/db/scene_save_dialog.cpp) and [scene IO](../../lib/src/bg2e/db/scene.cpp).

## Work

- Add dedicated prefab path, inspection and document helpers under `bg2e::db`. Preserve the legacy `SceneArtifactType::Prefab` JSON contract. Expose the new DB API through the module headers. Keep helpers that only support implementation private.
- Load a selected directory by deriving its exact same-name file. Allow a matching file as programmatic input. Resolve trailing separators and relative paths. For saving, selections `P/Chair`, `P/Chair.bg2prefab` and `P/Chair/Chair.bg2prefab` all target `P/Chair/Chair.bg2prefab`. Preserve dots inside names. Inspect without creating directories.
- Check spelling on case-insensitive filesystems, file kinds, invalid names, symlinks, conflicts and containment. Distinguish new, empty, existing prefab and unrelated nonempty destinations. Refuse replacement of unrelated content. Report the final package target for confirmation.
- Implement `readPrefabDocument` and `writePrefabDocument` as representation IO. Share JSON handling where compatible. Validate the prefab envelope separately from playback and scene validation. Preserve unknown component data in document IO. Writing a representation alone must never replace a whole package.
- Keep failures recoverable with actionable paths and diagnostics. Account for progress in file IO and parsing. Use the existing callback shape and prepare for the staged operations in step 08.

## Completion evidence

Exercise or trace the three save inputs, directory load, wrong names, link collisions, unrelated folders, unsupported versions and camera-free documents. Check legacy scene and SDK paths remain unchanged. Update [progress](progress.md).
