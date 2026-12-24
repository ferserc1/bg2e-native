# 10 — Verify the complete workflow and document it

Depends on [09](step_09.md). Review every outstanding item in [progress](progress.md). Prefer existing functional probes under `tests/db/scene_resources`, `tests/draw/drawable_resources` and `tests/draw/composer_library` where applicable. Use disposable package copies for destructive scenarios. Respect the repository's build and CMake permissions.

## Functional acceptance

| Scenario | Expected result |
| --- | --- |
| Move a saved package and remove source models, scene and catalog | Only files below the moved directory are needed |
| Camera-free subtree with an unregistered component | Valid nodes and components load with at most a warning |
| Equal independent owners, shared instances, ownerless group, second insertion | Edits affect only intended identities |
| Full owner materials, partial instance changes, null texture, sampler changes | Original defaults and overrides survive save, load and resave |
| Nested transforms, zero scale followed by a valid scale | No baking, singular inversion or interrupted recovery |
| Indexed geometry, optional UV1 and known little-endian fixture | Correct topology, UV orientation and reconstructed tangents |
| Relative image folders, name collisions, fonts and other known dependencies | Paths resolve inside the package and required files survive overwrite |
| Overwrite, cancellation and publication error | Obsolete files disappear on success, prior package survives an aborted save |
| Broken buffers, invalid references, destination conflicts | Recoverable diagnostics and no partial insertion or destructive replacement |
| Complete scene save after prefab insertion | Reopened scene is independent of the prefab |
| Existing scene JSON, model import and SDK catalog prefab | Existing behavior remains intact |

Include progress and cancellation as functional behavior only. Do not add performance or responsiveness tests. Record which evidence is static, automated or manual. Never claim an unexecuted check passed.

## Documentation and handoff

- Reconcile the step 01 specification and fixture with the implementation. Document API ownership, CPU and GPU load paths, callback threading, diagnostics, package layout and the TypeScript typed-array interpretation.
- Update Composer instructions for directory selection, save naming, overwrite, warnings and cancellation. Document that scene and prefab directories are engine-managed and should never be edited manually. Explain automatic prefab folder replacement and existing manual scene cleanup separately.
- Document the difference between portable files, older JSON subtree imports and SDK library links. Note any limitations for opaque plugin dependencies.
- Check links, scope and whitespace. Update [progress](progress.md) with the final state, remaining verification and evidence. Keep any unverified items explicit.
