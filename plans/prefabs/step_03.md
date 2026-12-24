# 03 — Encode and decode indexed geometry

Depends on [01](step_01.md) and [02](step_02.md). Compare [BG2 IO](../../lib/src/bg2e/db/mesh_bg2.cpp) and [the glTF decoder](../../lib/src/bg2e/db/scene_gltf.cpp). Keep this codec independent of filesystem and graphics context.

## Work

| Buffer | Wire elements per entry |
| --- | --- |
| vertex | 3 × IEEE 754 float32 |
| normal | 3 × IEEE 754 float32 |
| texCoord0 | 2 × IEEE 754 float32 |
| texCoord1 | 2 × IEEE 754 float32, optional |
| index | 1 × uint32 |

- Write each array as standard padded Base64 over packed little-endian bytes. No stride, padding between elements, binary headers or raw GLM struct copies. Use engine UV orientation. Do not flip V. Support exactly the five attributes above.
- Preserve indexing. Remap referenced vertices to local indices per submesh, reusing repeated indices. On decode reconstruct shared mesh arrays with corrected offsets. Copy UV0 when UV1 is absent. Generate tangents using the engine convention. Leave transforms unapplied.
- Validate encoded length, alphabet, padding, allocation arithmetic, scalar alignment, finite floats, vertex counts, triangle counts and index ranges before access. Report the geometry ID, submesh and attribute on error. Keep partial data private and release it on failure.
- Provide CPU work units for progress and cancellation. Avoid changing existing BG2 and glTF behavior.

## Completion evidence

Check the fixture, repeated indices, two submeshes sharing source vertices, absent UV1, malformed Base64, incompatible counts and bad indices. Verify known little-endian bytes can be viewed directly as Float32Array and Uint32Array after decoding on little-endian hosts. No TypeScript SDK change is required. Update [progress](progress.md).
