# 01. Remove reverse dependencies

[Plan](summary.md) · [Next](02-edit-strategy.md)

Keep the public API, serialized bytes where deterministic, diagnostic semantics and edit behavior stable. This step introduces no SDK features.

## Current coupling

- [Library.hpp](../../lib/include/bg2e/lib/Library.hpp) forward-declares `db::LibraryEditSession` and makes it a friend of NodeList. [Removal](../../lib/src/bg2e/db/LibraryEditSession.cpp) manipulates the private vector so it can roll back without invalidating existing handles.
- [library.cpp](../../lib/src/bg2e/db/library.cpp) defines `lib::detail::LibraryCodec` in the persistence implementation. It calls database warnings, packaging and metadata helpers directly. Moving the file alone would retain this dependency.

## Work

1. Inventory access to private node values, lists, metadata, material texture references and handle invalidation. Identify the minimum operations the database requires.
2. Introduce private library-owned helpers for reversible detach, restoration in original sibling order and final invalidation. Replace direct vector access. Public NodeList removal invalidates handles immediately, so it cannot substitute for reversible removal.
3. Isolate copying, swapping and synchronizing catalog values in lib. Keep parsing, storage diagnostics, path relocation, model dependency reads and atomic publication in db. Pass plain values or library-owned operations across the boundary. Keep authored broken paths available for diagnostics until existing save rules apply.
4. Remove the db friendship and forward declaration. Inspect private implementations as well as headers for reverse references, including code inside a lib namespace in db files. Keep filesystem checks intrinsic to ResourceReference and its directory containment rules.
5. Preserve public db result and warning types. Map internal diagnostics at the boundary, retaining UUID, property, message and order. Avoid moving transaction ownership into the model.

## Handoff

Document the resulting direction `db → lib` and the removal rollback mechanism. Successful edits preserve surviving node addresses, failed edits preserve selections, and committed removals invalidate descendants. Carry these expectations into step 03.
