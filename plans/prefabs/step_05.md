# 05 — Save a complete replacement package

Depends on [04](step_04.md). Inspect the publication, image export and collision handling in [resource IO](../../lib/src/bg2e/db/draw_resource_io.cpp) and the [dependency manager](../../doc/api/db/SceneResourceManager.md).

## Work

1. Implement dedicated `savePrefab` entry points for a selected subtree with engine, destination, optional `scene::SceneProgressCallback` and a report-taking form consistent with `SceneSaveReport`. Keep UI confirmation outside DB serialization. Use a common private capture, package and commit pipeline for direct and staged callers.
2. Create a unique sibling staging directory on the destination filesystem. Keep the existing package readable while copying resources, especially when it is the source. Materialize required images using established filesystem, procedural and GPU export paths. Include other known dependencies such as environment maps, text materials, fonts and notices. Use registered resource knowledge for plugins and diagnose unresolved dependencies.
3. Deduplicate files by source identity, reserve collision-free names and rewrite every reference relative to the final package root. Preserve nested references. Reject escapes, absolute external dependencies and remaining library or model links. Keep the live document unchanged. Write the named JSON last and validate the staged package before replacement.
4. Recheck the approved target before publishing. Retain the old directory under a unique sibling backup name, rename the stage into place and restore the old directory if publication fails. Keep a recoverable backup and report its location if restoration fails. Remove backups only after successful publication. Report cleanup failures separately. Never delete unrelated destinations or follow links during cleanup.
5. Honor cancellation before commit. Finish or roll back a commit already in progress. Do not run automatic scene cleanup. Replacement itself removes unused files. Leave ordinary scene saves untouched.

## Completion evidence

In disposable directories cover first save, overwrite using an existing texture as input, loss of a formerly used texture, filename collisions, missing sources, cancellation, failure before commit and failure after moving the old folder. Check the original survives unsuccessful publication. Record outcomes in [progress](progress.md).
