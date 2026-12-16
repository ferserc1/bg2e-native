# 03 — Configure Composer history depth in source code

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires [step 02](step_02.md).

## Work

1. Define a single source-level constant in Composer near Dispatcher history construction, for example `static constexpr int maxHistoryCommands = 5;`. Enforce the range 1–10 at compile time. Pass this value to every Composer document history. Changing it and rebuilding Composer must suffice to adjust the limit with the precompiled engine. Use an entry-count-only path in the engine history. Preserve the existing behavior of unrelated clients. The current Dispatcher inherits 256 entries and 1 GiB from CommandHistoryLimits.
2. Remove byte accounting from this path throughout preparation, previews, commit, undo, redo and eviction. Remove obsolete size and growth computations from Composer commands and scene retention. Avoid dummy estimates and calls to memory() or memoryForUpdate() for accounting. Review the existing pure virtual requirements and release sink during API design.
3. Move actual validation out of accounting methods, including target identity, property path, value type and finite-number checks. Remove string restrictions imposed solely by history sizing. Separate resource ownership and deferred graphics cleanup from size estimates, including Dispatcher's resourcesPending signal. Keep the existing safe release boundary.
4. After a successful recorded edit, discard invalid redo entries and evict the oldest applied commands until the combined history fits. Count one completed interaction as one step. Preserve selection preferences, saved-state tracking and fault handling. A cancelled, failed or unchanged edit must leave history intact.

## Acceptance and handoff

With the default setting, commit six distinct edits and undo five. Verify that the first edit remains applied. Repeat with the constant set to three and four committed edits, then restore the default. Redo all available steps, branch after undo, cancel a drag at capacity and exercise a saved state across eviction. Check long strings and built-in geometry, texture and subtree eviction. Verify that no history operation requests a size from a plugin or depends on a byte threshold.

Update [progress](../progress.md) with evidence and pending checks. Next [step 04](step_04.md).
