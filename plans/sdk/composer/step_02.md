# 02 — Expose reflected component editing in the engine

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires [step 01](step_01.md).

## Work

1. Extend bg2e::plugin::ComponentRegistrar to declare editable components during existing registration. Reuse the registered stable type, factory and reflection metadata. Keep existing runtime registrations usable. Validate ownership, duplicates and incompatible metadata through the existing registration path.
2. Move generic type lookup, property eligibility, path resolution and value validation from Composer into the engine. Support reflected numbers, booleans and strings, including target identifiers. Respect read-only metadata and report unsupported edits precisely.
3. Expose the resulting API through installed engine headers. Keep implementation details private and independent of Composer, ImGui and graphics initialization. Use the same registration in Player.
4. Observe the [implementation version freeze](../summary.md#version-freeze-during-implementation). Keep the application plugin's product version independent.

## Acceptance and handoff

Use an existing reflected component registration to inspect editable fields using the public engine API outside Composer. Check duplicate registration, invalid metadata, ordinary runtime-only registration and a read-only property.

Update [progress](../progress.md) with evidence and pending checks. Next [step 03](step_03.md).
