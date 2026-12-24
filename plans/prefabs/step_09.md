# 09 — Integrate portable prefab import and export in Composer

Depends on [08](step_08.md). Inspect [File actions](../../apps/bg2e_composer/src/actions/File.cpp), [Import UI](../../apps/bg2e_composer/src/workspaces/scene/ImportUi.cpp), [StageScene](../../apps/bg2e_composer/src/StageScene.cpp), the import queue and the library workspace.

## Work

1. Register import and export actions under the appropriate top-level menu in the actions directory. Keep callbacks small and preserve existing actions, shortcuts, workspace order and SDK library workflows. Follow the repository UI wrappers.
2. Open a portable prefab through a directory picker in editing applications. Derive the same-name document with the DB resolver. Keep ordinary model and legacy JSON file imports available. Route the portable type through the staged loader, bypassing camera requirements and strict plugin preflight.
3. Insert the completed subtree under the selected parent or scene root as one undoable operation. Recheck document and parent validity at adoption. Preserve existing scene path and selections for main camera and player. Update editor selection and dirty state according to normal import behavior. Show warnings without abandoning valid imports.
4. Export one selected subtree. Use a native save-file dialog filtered to `.bg2prefab`. Resolve the final target before deciding whether to ask for overwrite. Avoid duplicate prompts. A native confirmation for one file does not itself authorize removal of unrelated directory contents. Confirm replacement of the actual existing prefab folder. A cancelled dialog starts no work.
5. Connect staged jobs to the status bar or loader, report completion and diagnostics, and route cancellation through existing operation controls. Export must not change the open scene path, clear its dirty flag or create an edit command. Retain the source selection on failure.

## Completion evidence

Check directory import, extension and extensionless export, existing target confirmation and cancellation, no selection, repeated insertions, undo and redo, missing plugins and SDK coexistence. Record results in [progress](progress.md).
