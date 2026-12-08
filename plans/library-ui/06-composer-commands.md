# 06. Composer commands

Use Composer's existing command, memento, retention, and material editing conventions. Review the material command and import command APIs before adding new types.

- **Open Library** records the previous and next browser catalogs and their current groups. Undoing the first open leaves the browser empty. Undo and redo restore the group location. Selection does not need restoration. Use a group identity that is independent of editable IDs and UUIDs, with a root fallback when that group no longer exists.
- **Apply Library Material** applies the modifier to every selected submesh, including selections spanning drawables and instances. Use the existing workflow for editing instance appearance. Capture before/after state and the resources needed to replay it independently of the library, including textures. Redo restores the result of the original operation.
- **Insert Library Model** resolves the model path and uses existing `bg2e::db` loaders. Retain the realized model, resource ownership, and scene insertion state needed for undo and redo. Replaying a command must continue to work after changes to the library or its resource files.
- Keep all three commands in the scene workspace's history. Use existing resource lifetime and scene-update boundaries.

Automate replay and state transitions where they fit the existing CTest command probes. The user verifies in Composer that closing or editing a catalog after undo leaves the original material or model available on redo.
