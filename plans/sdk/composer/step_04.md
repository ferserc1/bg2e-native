# 04 — Move structural commands and cloning into the engine

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires [step 03](step_03.md).

## Work

1. Extract the reusable parts of EditMembership, SceneRetention, SceneStructure and branch operations into engine commands and scene helpers. Use the registered factory to create detached components and validate identity, attachment, conflicts and order before mutation.
2. Retain the actual detached instance for undo. Restore node identity, component order, sibling positions and references. Keep duplication separate from reattachment. Create independent copies using the component clone contract and remap internal references where supported.
3. Apply the same rules to mixed trees, deletion, duplication, import and replacement. Validate the entire affected branch before mutation. Keep special built-in resource handling working and report the failing type if an operation cannot be completed.
4. Connect inspector creation and removal to the shared commands. Replace the blanket plugin rejection and closed type checks for eligible components. Composer supplies the active document, selection and UI effects.

## Acceptance and handoff

Add, remove, restore and duplicate an existing component and a mixed subtree through Composer. Verify instance identity on undo, independent state on duplication, selection restoration and atomic failure for an invalid descendant.

Update [progress](../progress.md) with evidence and pending checks. Next [step 05](step_05.md).
