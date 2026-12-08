# Modal dialogs and JSON editing

## ModalDialog

Include `<bg2e/ui/ModalDialog.hpp>`. Configure the caption with `setTitle` and
the opening size in logical UI units with `setSize(width, height)`. Call
`open()` and draw the supplied content with `draw(callback)` on the UI
thread every frame while `isOpen()` is true. `close()` requests programmatic
dismissal. The normal dismissal controls include Escape and the close button.

Use `setBusy(true)` while a job is running to disable user interaction and
dismissal. `isBusy()` reports this state. A visible modal captures input in
both states. The SDK main loop uses `ModalDialog::blocksInput()` to prevent
scene input, application shortcuts, and file drops from reaching underlying
tools. Custom event routers should honor the same gate.

## JsonValueDraft

Include `<bg2e/ui/JsonValueEditor.hpp>`. A draft deep-copies its input and
returns a detached snapshot through `value()`. A null input pointer
represents JSON null. Cyclic data, nonfinite numbers, and trees beyond the
supported depth are rejected.

A `JsonValueDraft::Path` starts at the root. Use strings for object member
keys and `std::size_t` for array indices. An empty path identifies the root.
`setValue` replaces the addressed value, `insertMember` and `insertElement`
insert JSON null, and `renameMember` operates on the addressed object.
`remove` removes a member or array element. Operations return false for
invalid paths or incompatible operations such as removing the root or
inserting a duplicate key.

## JsonValueEditor

Call `setTitle` if needed, then `open(value, submit)`. The modal can edit
every JSON value type, including root scalars, arrays, and objects. Enter
object keys and string values as literal text. String values support multiple
lines. JSON serialization escapes quotes, backslashes, and control characters
automatically. Call `draw()` each frame while `isOpen()` is true. Save hands
a detached snapshot to the `Submit` callback. Return normally to close the editor or
throw an exception to present an error and keep the draft available.
Cancel, Escape, the close button, and programmatic `close()` discard the
unsubmitted draft.
