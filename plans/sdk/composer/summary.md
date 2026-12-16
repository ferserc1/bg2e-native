# Phase 2 — Application components in Composer

**Entry** Complete [versioning](../versioning/summary.md). Review concrete public API changes in step 01 before implementation.

## Outcome

The application plugin implements game, demo or application behavior. A developer registers a component and describes its settings through existing reflection. Composer automatically provides inspector creation, removal, property editing, undo/redo, duplication, save/load and simulation. Player runs the same component from the same scene. Adding another ordinary reflected type requires rebuilding only the plugin.

## Responsibilities

- **Plugin** implements runtime behavior and supplies its factory, reflected settings and normal persistence and cloning behavior. Ordinary reflected components require no project-specific editor code, commands, mementos or size estimates.
- **Engine** provides the plugin declaration and all reusable component editing functionality currently implemented in Composer. Extract shared structural commands, reflected property transactions, mementos, validation, retention and cloning into the public engine API. Keep helpers internal where possible. Reuse existing command, scene and reflection infrastructure.
- **Composer** connects inspector interactions to the engine API and manages the active document, selection, workspace, redraw and simulation controls. Preserve specialized built-in behavior. Expose an optional registration point for project tools compiled into Composer. These tools can use existing specialized commands and access plugin components through shared C++ interfaces and `dynamic_cast`. Player runs the same module independently of editor code.

## Validation boundary

Phase 2 uses existing repository components and scenes for regression checks. Phase 3 implements and validates all three application examples in a generated SDK project. See the [handoff](step_07.md).

## Fixed plugin session

Composer loads plugins at startup and unloads them on exit. The engine API permits dynamic loading and unloading, but Composer exposes neither operation during a session. The loaded modules therefore remain available throughout editing, undo/redo and simulation. This removes the need for additional unload protection in editor commands, mementos or callbacks. Use the existing engine startup and shutdown sequence. Restart the host after rebuilding a module.

## History policy

Configure the maximum number of retained commands in Composer source through a single named compile-time constant. Default to five and enforce a maximum of ten. Evict the oldest commands after successful new edits. History has no byte budget or size-reporting requirements. Keep object ownership and safe resource destruction independent of accounting.

## Implementation order

1. [Map Composer behavior to the engine API](step_01.md)
2. [Expose reflected component editing in the engine](step_02.md)
3. [Configure Composer history depth in source code](step_03.md)
4. [Move structural commands and cloning into the engine](step_04.md)
5. [Move reflected value commands and mementos into the engine](step_05.md)
6. [Integrate persistence, simulation and optional editor extensions](step_06.md)
7. [Document the API and hand off SDK validation](step_07.md)
8. [Repair test compilation and execution](step_08.md)

Follow the [resume protocol](../summary.md#resume-protocol) after every step. Builds and runtime checks require explicit authorization.
