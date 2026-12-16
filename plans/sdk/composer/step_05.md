# 05 — Move reflected value commands and mementos into the engine

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires [step 04](step_04.md).

## Work

1. Extract generic EditProperty behavior from ComponentCommands.cpp and SceneCommands.cpp. Use existing reflection to read, compare, capture and restore owned values. Record the actual result after setter normalization. Share this implementation with compatible built-ins.
2. Implement begin, preview, commit, cancel, undo and redo with the engine command and transaction APIs. Capture the initial value once, restore it on cancellation and replay the recorded final value on redo. Keep document generation and target checks at the dispatch boundary.
3. Route ComponentInspector edits through those commands. Composer handles selection changes, cancellation on document switches, dirty state, redraw and scene invalidation. Preserve existing specialized built-in editors and standalone inspector usage.
4. Keep gameplay callbacks in simulation and Player. Changing a trigger setting in the inspector must never execute the trigger's enter or exit behavior.

## Acceptance and handoff

Edit a number, string and boolean. Confirm a continuous drag consumes one entry, cancellation restores the original value and stale or read-only edits leave the document untouched. Verify undo and redo after component removal and restoration. Exercise the same generic command outside Composer.

Update [progress](../progress.md) with evidence and pending checks. Next [step 06](step_06.md).
