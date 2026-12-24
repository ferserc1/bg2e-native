# 01 — Freeze the portable document contract

Read [the plan](summary.md) and [progress](progress.md). Compare [DrawableSceneFormat](../../doc/api/db/DrawableSceneFormat.md), [the native scene template](../../scripts/templates/application/content/scene/default/default.json) and [the library template](../../scripts/templates/application/content/library/library/prefabs/assembly.json). The legacy test scene uses a different discriminator.

## Work

1. Write the v1 reference under `doc/api/db/` and link it from the DB index. Specify exact field types, defaults, required keys, path base, transform conventions and error handling. Use `version: {"major":1,"minor":0,"rev":0}` and the envelope from the summary. Use the scene node shape including IDs, flags, components and children. Keep joints as components.
2. Define `drawables[id]` with a display name, original drawable transform and ordered submeshes. Each submesh carries original name, group, visibility, local transform, full material and buffers. Define original tracing defaults and placement overrides consistently with the cache. Use existing matrix serialization.
3. Both placement types use `type`, `priority`, `drawableId`, `rayTracingEnabled` and ordered `submeshes`. Preserve owner display names. Owners write full properties. Instances accept complete records and sparse overrides. Empty records inherit. Missing texture fields inherit and explicit null clears. Preserve sampler overrides.
4. Require a unique local identity per independent owner, at most one owner per ID and any number of instances, including ownerless groups. Disallow ambiguous path plus ID, unresolved IDs and incompatible submesh counts. Generated components with their own serialization retain that behavior.
5. Create a minimal camera-free fixture with one indexed triangle, complete owner, linked instance with a changed property and a second group with only an instance. Include real decodable bytes and actual material fields. Include an empty-index example for a transform-only subtree.

## Completion evidence

Parse the JSON independently, decode the fixture and check counts and values. Confirm no dependency on a model or catalog. Record fixture paths and the exact matrix and appearance conventions in [progress](progress.md).
