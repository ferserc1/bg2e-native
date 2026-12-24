# 07 — Realize resources and preserve sharing

Depends on [06](step_06.md). Review [cache architecture](../../doc/architecture/drawable_caches_and_instances.md), [DrawableCache](../../lib/src/bg2e/draw/DrawableCache.cpp) and both drawable components.

## Work

1. Add the engine-backed `loadPrefab` form and support realization in the destination document cache. Share the CPU import path. Honor the existing engine and cache lifetime rules for standalone and inserted trees.
2. Realize one fresh resource per local ID per insertion. Register in-memory geometry with original material attributes and original transforms before applying owner edits. Keep required diagnostic names. Avoid filesystem aliases and cross-insertion reuse. Keep ownerless resources alive through instance ownership.
3. Bind each independent owner and each instance to its intended resource. Restore the complete owner state without mutating original defaults. Check `bindResource`, `overlayAppearance` and the pending-data path. Plain `setResource` initializes defaults and can lose edits. Apply instance overrides once, with the original transform basis and correct texture paths. Preserve tracing and editable material isolation.
4. Keep candidates detached until realization succeeds. Release temporary cache uses and new unreferenced entries on failure or cancellation. Never unload unrelated resident resources. Ensure undo and redo retain the intended identities.
5. Check that a subsequent complete scene save exports private models and dependencies, including ownerless geometry. A reopened scene must survive removal of the imported prefab. Preserve existing reference-only save diagnostics for resources that still need a full export.

## Completion evidence

Compare owner and instance identities after two insertions, edit independent and shared geometry, change instance materials, and check transform and UV fidelity. Include deferred CPU realization, removal of an owner, complete scene save and reload, and recovery from failed binding. Update [progress](progress.md).
