# 04. Modal and JSON editor

Review `bg2e::ui::Window` and existing confirmation or popup wrappers. Reuse a suitable modal API if available. Otherwise add a reusable modal wrapper using the same lifecycle and naming conventions.

- A visible modal makes the rest of the app visibly inactive with a translucent full-window backdrop. It consumes outside mouse input and prevents background actions or shortcuts. The analyzer can display a busy state that blocks interaction while scanning.
- Add a reusable `JsonValueEditor` based on `json::JsonNode`. Support string, number, boolean, null, array, and object values at the root and recursively. Support insertion and deletion of members and elements, editing keys, and changing value types.
- Use a deep draft so edits cannot leak into the underlying catalog before **Save**. **Cancel** or dismissal discards the draft. **Save** submits the entire value. If submission fails, keep the modal open with the draft and report the error.
- Keep formatting, persistence, and library-specific labels outside the JSON value editor.

Automate draft isolation and structural edits through the UI-independent state where practical. The user checks the backdrop, keyboard and mouse blocking, and Save/Cancel behavior in Composer.
