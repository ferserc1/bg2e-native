# Portable prefabs

Implement a portable, editable scene subtree in bg2e-native and Composer. A prefab owns its directory. Moving that directory must preserve the subtree even after the source scene, models, library and other prefabs disappear.

## Starting or resuming work

Read [progress.md](progress.md) first, then this summary, the current step and the applicable repository instructions. Follow the user's requested scope. This plan records decisions and does not start implementation.

| Step | Deliverable |
| --- | --- |
| [01](step_01.md) | Versioned JSON contract and reference fixture |
| [02](step_02.md) | Directory resolution and document IO |
| [03](step_03.md) | Indexed geometry and Base64 codec |
| [04](step_04.md) | In-memory subtree capture and material records |
| [05](step_05.md) | Resource packaging and recoverable directory replacement |
| [06](step_06.md) | Shared deserialization and CPU prefab loading |
| [07](step_07.md) | Cache binding, independent insertions and scene persistence |
| [08](step_08.md) | Progress, cancellation and staged execution |
| [09](step_09.md) | Composer import and export |
| [10](step_10.md) | Functional verification and user documentation |

## Decisions shared by all steps

- Store JSON at `Name/Name.bg2prefab`. Use `fileType` = `bg2e::prefab`, version 1.0.0, a local `drawables` object and a `scene` array with one root. Cameras and players are optional. Insertion leaves the destination's selections alone.
- Store all model geometry inside the index, including resources used only by instances. Local `drawableId` references replace external model paths. Preserve the difference between independent owners and shared instances. Keep node IDs separate from resource IDs.
- Use tightly packed, little-endian Base64 arrays per submesh for positions, normals, UV0, optional UV1 and indices. Keep materials readable as JSON. Textures and other required files live under the package root.
- Reuse typed scene traversal, component factories, materials, caching and progress. Unregistered components produce at most a warning during import. A prefab needs no playback validation.
- Add dedicated prefab entry points in `bg2e::db`. Preserve existing public component signatures, scene contracts, legacy JSON imports and SDK library prefabs. Keep operation state explicit and private. Never route geometry through temporary BG2 files.
- Compose a complete replacement directory on save. Document that the engine manages scene and prefab folders and users should not edit them manually. Only prefab save replaces a whole folder. Existing scene cleanup stays manual.
- Keep Composer's loader visible during import and export. Use existing operation infrastructure. Functional checks only. Performance and responsiveness tests are out of scope.
- Leave future scene geometry indexes, TypeScript implementation, changes to BG2, and unrelated public API changes outside this work.

## Working rules

Follow [AGENTS.md](../../AGENTS.md), including recoverable diagnostics, source style, build and API permissions. Read the required architecture reference before editing engine internals. At planning time no root `skills.md` was present. Check again and consult the [architecture index](../../doc/architecture/index.md) and relevant module documents. Keep code, files and documentation in English. Do not compile or modify CMake files without the user's explicit request. Record checks that could not run. Do not invent a separate approval gate for each step.

Useful references include [scene JSON](../../doc/api/db/DrawableSceneFormat.md), [resource IO](../../doc/api/db/DrawResourceIO.md), [cache ownership](../../doc/architecture/drawable_caches_and_instances.md), [SDK prefabs](../../doc/api/db/Library.md) and [Composer operations](../../doc/architecture/composer_blocking_operations.md).
