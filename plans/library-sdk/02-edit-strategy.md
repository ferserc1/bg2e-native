# 02. Extract the standalone policy

[Plan](summary.md) · [Next](03-refactor-coverage.md)

Refactor the existing behavior first. Leave standalone as the only active policy through step 03.

## Responsibilities

| Owner | Work |
| --- | --- |
| [db::LibraryEditSession](../../lib/include/bg2e/db/LibraryEditSession.hpp) | Validate session handles, gather filesystem facts, coordinate plan and commit, stage files, publish the catalog and roll back |
| Private lib editing strategy | Decide what to register, reuse or copy, choose logical IDs and produce proposed changes from catalog data and supplied facts |
| db storage helpers | Read model dependencies, detect filesystem collisions, copy packages, encode icons and write documents |
| Composer | Own selection, draft settlement, GPU export and history |

1. Extract the existing standalone import decisions into a private strategy in `lib/src/bg2e/lib/`. Keep simple shared operations such as group edits and metadata changes common. Avoid an abstract filesystem API or a strategy method for each widget.
2. Preserve [session planning](../../lib/src/bg2e/db/LibraryEditSession.cpp) and commit semantics. Supply normalized inputs and actual destination collisions from db, including filesystem case and normalization behavior. Reject plans from another catalog and recheck destinations at publication.
3. Preserve the existing standalone layout, automatic ID generation, repeated packages, eligibility review, recovery, removal, icon publishing, warnings and immediate persistence. Leave ordinary `db::saveLibrary` behavior intact. No automatic groups or rewriting of standalone references.
4. Use stateless strategies where practical. Decide how the session retains its policy without accidentally changing the exported class layout or leaking strategy headers. Review any ABI change before implementing it.
5. Extract the current [Composer default location](../../apps/bg2e_composer/src/workspaces/library/LibraryWorkspace.cpp) into [PlatformTools](../../lib/include/bg2e/base/PlatformTools.hpp) as `defaultLibraryPath()`. Return the absolute JSON path under `documentsPath()/bg2e Composer/libraries/default.json`. Keep creation and alternate-session behavior in the host. Do not select or create a catalog from path lookup.

## Handoff

The default path, visible UI, import results and standalone web packages are unchanged. The session can later select a second policy without requiring lib to know about MainLoop, Composer, db or GPU objects.
