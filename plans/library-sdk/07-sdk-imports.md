# 07. Register and reuse SDK geometry

[Plan](summary.md) · [Next](08-prefabs.md)

Implement the second private lib strategy behind the session introduced in step 02. Use the same library schema. Keep standalone operations and ordinary database saves unchanged.

## Plan a single import transaction

1. Gather resource descriptors in db or the exporting host. Include the source catalog when known, normalized physical source, dependency inventory, live resource identity and geometry revision where available. Keep GPU types out of the strategy.
2. Reuse a valid existing destination model link anywhere in the catalog. Otherwise identify repeated uses within the operation, then consult registered destination originals. A different material or placement alone must not create another geometry. Never infer equivalence from filename, ID, folder collision or display name alone.
3. For explicit model imports create the requested user-facing ModelNode. For otherwise unregistered prefab dependencies create a conventional root GroupNode with ID `drawables` on demand and a ModelNode per missing original. Propose hidden entries with readable display names and stable generated sibling IDs. Check generated paths by resolving them back to the intended nodes. Report existing ambiguous or incompatible reserved groups without hijacking a user's node or prohibiting manual duplicate IDs elsewhere.
4. db stages each required BG2 and its dependencies once using [ModelDependencies](../../lib/src/bg2e/db/ModelDependencies.cpp). Keep physical folder names portable and independent of logical IDs. Return a mapping from source uses to destination ID paths for step 08.
5. Extend [LibraryEditSession](../../lib/src/bg2e/db/LibraryEditSession.cpp) beyond its current single-parent batch. Publish the generated group, model entries, prefab document and chosen user-facing entry together. Revalidate collisions, source revisions and catalog/session identity. Publish dependencies before the catalog. On failure roll back new files and entries, preserving existing packages, handles and unrelated edits.

## Reuse scope

Within a live document use the same resource identity and revision. For external repeated references use the same normalized source and unchanged dependencies. Reuse known catalog links and verified existing physical originals across imports. Do not collapse independent edited owners just because they once shared a filename. Save As destinations are not source aliases.

**Open decision before finalizing the importer.** For independent copies at different paths, decide whether v1 should recognize identical packages. The conservative proposal keeps uncertain matches separate. If required, compare the actual model and resolved dependencies, verify candidates after any fingerprint match and account for changed texture contents. Avoid merging independent resources by geometry alone. Document the chosen coverage in step 10.
