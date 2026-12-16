# 06 — Implement Update and Add platform safely

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 05.

## Common rules

Implement both updater front ends with an explicit maintenance mode. Read the project and source version records before exporting. Use the native toolchain to identify OS and architecture. Build Debug and Release by default, or only the specified configuration. Accept an absent, empty or populated `sdk/platforms/` in both modes. Stage all requested builds and validate them before changing the project.

Protect `plugin/`, `shared/`, `editor/`, `content/`, product settings, custom packaging and the developer's `.gitignore`. Work independently of project Git metadata. Restore the original state on failure, including whether the platforms directory existed.

## Add platform

1. Require exact agreement on all three versions (engine, SDK and plugin API). Reject a mismatch before building or writing. Show expected and actual versions and direct the developer to Update. A different engine commit alone is acceptable.
2. Create the parent directory if needed. Install or replace only the requested `sdk/platforms/<os>_<architecture>_<configuration>/` directories, including paired headers, manifests and shaders. Preserve other configurations and platforms.
3. Always preserve Composer and Player sources, common headers, assets, helpers and the project release record. Reject host refresh switches in this mode.

## Update

1. Allow release changes. Refresh both Composer and Player by default. Allow independent exclusions, including keeping both. Check selected sources for local edits, renames and deletions before replacement. Report conflicts for resolution and leave excluded sources alone. Document possible breaking changes and the developer's responsibility for retained host compatibility.
2. Refresh SDK headers, assets, helpers and licenses. Replace the entire `sdk/platforms/` tree with the staged current-platform builds on every Update. This includes removing manually copied directories, other architectures and unselected configurations. For example, a Debug-only Update leaves only the current Debug directory.
3. Keep the previous tree and replaced files available for rollback until the new release record is published last. On success remove temporary backups and report the installed configurations and how to restore other platforms with matching binaries or Add platform.

## Acceptance and handoff

Exercise both modes with missing, empty and populated directories. Verify version checks, manual transfer, per-configuration replacement, all host selections, conflict handling and rollback after an injected copy failure. Confirm Add platform preserves both hosts and unrelated binaries. Confirm Update leaves exactly the requested new directories and preserves project-owned files.

Update [progress](../progress.md) with evidence and pending checks. Next [step 07](step_07.md).
