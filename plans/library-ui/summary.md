# Library UI implementation plan

## Objective

Expose reusable library browsing and editing in `bg2e::ui`. Composer uses the read-only browser to open libraries, insert models, and apply materials through its scene history. A separate library workspace edits a catalog and its resources immediately, with its own UI and no undo or redo actions. The existing `bg2e::lib` catalog and `bg2e::db` version 1.2 persistence are the starting point.

## Implementation order

| Step | Scope | Depends on |
| --- | --- | --- |
| [01. Catalog editing](01-catalog-editing.md) | Editable UUIDs and stable identity for UI state | Existing catalog |
| [02. Material modifier editing](02-material-modifier-editing.md) | Optional properties and capture from material attributes | Existing material modifier |
| [03. Persistent edits and resource analysis](03-persistence-and-resources.md) | Immediate edits, model import, and the analyzer | 01, 02 |
| [04. Modal and JSON editor](04-modal-and-json-editor.md) | Reusable blocking dialog and draft-based editing of JSON values | Existing UI and JSON APIs |
| [05. Reusable library widgets](05-library-widgets.md) | Read-only browser, editor, material controls, and resource dialog | 01–04 |
| [06. Composer commands](06-composer-commands.md) | Undoable opening, model insertion, and material application | 01–03, browser events from 05 |
| [07. Composer workspaces](07-composer-workspaces.md) | Panel layout, actions, shortcut scopes, and manual acceptance | 05, 06 |

## API design rules

- Mirror the closest existing SDK API in naming, argument order, ownership, result types, diagnostics, and lifecycle. Review the existing header and its callers before settling any new public signature. Match established patterns throughout the implementation, including UI dialogs, material controls, and Composer commands.
- Use `SceneResourceManager` as the reference for `LibraryResourceManager`. Keep the analysis, cleanup plan, and execution sequence recognizable. Document any necessary behavioral differences beside the API.
- Reuse shared engine code for library operations that other apps can use. Keep Composer's workspace, scene selection, document state, actions, and history in Composer. Keep ImGui out of public headers.
- Treat signatures in these plans as proposals. Preserve existing API contracts. Obtain explicit authorization before changing an existing public contract beyond the changes requested here.

## Starting and resuming work

1. Read the repository `AGENTS.md`, the [library specification](../../doc/libraries/specification.md), this summary, and [progress.md](progress.md). Check the working tree and the latest commit before editing. The specification covers the catalog format. This plan records the subsequent UI, history, and resource management decisions.
2. Open the first incomplete step whose dependencies are satisfied. Review its reference APIs and record the selected public names and any deviations from the analogous APIs in `progress.md`.
3. Record progress as work proceeds. Include changed paths, completed behavior, outstanding work, validation commands and results, blockers, and the next concrete action. Record pending manual checks separately from verified results. When handing off, leave enough detail for a new agent to resume from the current tree without repeating completed work.
4. Keep model replacement, exporting an instance as BG2, analyzing ID and UUID collisions, migrating version 1.1 material modifiers, and material previews outside this iteration.

## Verification ownership

- The agent adds focused automated tests where appropriate, registers **every new test in CTest**, and builds and runs those test targets. Permission to edit CMake is limited to adding or registering new tests and supplying their build requirements. Record the exact commands and results in `progress.md`.
- The user builds Composer and runs checks that require interacting with Composer. The agent provides a concise manual checklist with steps and expected results, then records those checks as pending user verification until the user reports the outcome.
- The agent does not build Composer or use it for manual verification. Build the minimum CTest targets required for automated checks. Where a check requires Composer itself, include it in the user's checklist.
