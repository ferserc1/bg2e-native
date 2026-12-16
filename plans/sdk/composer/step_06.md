# 06 — Integrate persistence, simulation and optional editor extensions

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires [step 05](step_05.md).

## Work

1. Verify scene/Node.cpp and ComponentFactoryRegistry round-trip stable types, reflected settings, defaults and node references. Move any remaining generic component persistence or clone logic required for reflected components into the engine.
2. Diagnose missing required modules and component types before editing or saving a scene that would silently lose data. Coordinate with scripts step 05 for project plugin identity.
3. Follow EvaluatedSceneSnapshot, SimulationLifecycle and SimulationSession. Reuse the engine clone operation to isolate simulation state. Verify enter and exit events, updates and stop. Return to the authored settings, poses and history after simulation.
4. Use an existing saved scene to check Player playback, startup and exit through the existing host sequence.
5. Provide an optional Composer registration hook for project tools compiled into the editor. Keep the default editor usable without project code. Give tools access to the selected component and the existing command dispatcher so specialized edits participate in undo/redo. Follow Composer action registration conventions and keep built-in tools working.
6. Use a project-owned abstract C++ interface declared in a header shared by Composer and the module. A tool uses `dynamic_cast` on the selected component and disables the operation when the interface is absent. Keep the implementation in the dynamically loaded module. Keep editor code out of Player. Phase 3 supplies the project directories and build dependencies.

## Acceptance and handoff

Save, close, reopen and simulate an existing serializable scene. Check the standard editor with no project extension and exercise existing specialized commands. Confirm runtime changes never enter the authoring history. Check missing plugin diagnostics and prevent lossy resaves.

Update [progress](../progress.md) with evidence and pending checks. Next [step 07](step_07.md).
