# 07 — Document the API and hand off SDK validation

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires [step 06](step_06.md).

See the [Composer regression and SDK handoff](validation.md).

## Work

1. Review the migration map from step 01. Document the engine API, reflected component registration, cloning, persistence, simulation, restart workflow and the source constant controlling Composer history depth. Record public version decisions and the headers required by the SDK exporter.
2. Document the optional compiled Composer extension hook, shared C++ interface and command dispatch path. Specify which changes require rebuilding the module, Composer or both.
3. Record regression results using existing components and scenes, including property cancellation, history eviction, built-in tools, persistence, missing types and simulation isolation.

## Handoff to phase 3

All example implementation, packaging and end-to-end verification belong to [SDK validation](../scripts/step_10.md) in a freshly generated standalone project using the installed headers and precompiled engine. Pass these requirements to the scripts phase.

- Project generation and maintenance must provide and preserve project-owned `shared/` headers and `editor/` sources. Configure CMake dependencies so the plugin and Composer consume shared headers and only Composer builds editor tools.
- Implement a light trigger and an elevator trigger with reflected settings. Add the second through a module-only change. Verify inspector creation, removal, editing, undo/redo, duplication, save/load, simulation and Player behavior after restarting the hosts.
- Implement a third component with a custom Composer tool. Verify a successful `dynamic_cast` across the module boundary, an unrelated selection, a reversible specialized command and incremental rebuilds after a shared header edit. Verify Player independently.
- Publish reproducible instructions and record results on Windows, Linux and macOS during phase 3.

## Acceptance

Prepare the final test pass with the documented API, existing regression results and the phase 3 validation checklist. Track example results under phase 3.

Update [progress](../progress.md) with evidence and pending checks. Next [step 08](step_08.md).
