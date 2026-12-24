# 08 — Connect progress and cancellation to staged work

Depends on [07](step_07.md). Follow [Composer operations](../../doc/architecture/composer_blocking_operations.md), [DocumentIo](../../apps/bg2e_composer/src/DocumentIo.cpp) and [SceneImporter](../../apps/bg2e_composer/src/SceneImporter.cpp).

## Work

- Use the existing `scene::SceneProgressCallback` shape for prefab loads, saves and relevant supporting IO. Define phase messages, processed units, totals, callback thread and lifetime. Cover geometry, nodes, textures and files, including a single large model and empty stages. Keep aggregate progress monotonic and reserve successful completion for adoption or publication.
- Share work units between direct DB calls and Composer's staged path. The DB layer must work without a UI or a running main loop. Do not call a complete synchronous load or save inside one editor frame.
- Use existing managed workers for detached file IO, JSON, Base64, mesh preparation, tangents and packaging. Construct components, inspect live state, retain resources and perform GPU work on the owning thread. Split capture and realization into batches between frames where required. Poll pending work instead of waiting on the UI thread.
- Use the existing loader and exclusive operation lifecycle for mixed work. Present stage information before expensive phases. Respect plugin leases, paused rendering, command admission and the existing import queue. Keep worker data independent of mutable scene objects.
- Carry cancellation, document generation and job identity through completion. Discard stale results before insertion or commit. Settle active GPU operations and release jobs, leases, temporary folders and loader state on every exit. Keep cancellation separate from an error and from a completed commit.

## Completion evidence

Trace or exercise callback ordering, cancellation before adoption and commit, document replacement, shutdown and failure cleanup. Confirm synchronous callers and Composer share the same semantics. No timing thresholds or responsiveness tests. Update [progress](progress.md).
