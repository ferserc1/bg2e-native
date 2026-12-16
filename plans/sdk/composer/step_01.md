# 01 — Map Composer behavior to the engine API

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires phase 1.

## Work

Trace a component from ComponentRegistrar, ComponentFactoryRegistry and reflection through ComponentInspector, SceneEditor.cpp, EditorTools.cpp, SceneStructure.cpp, SceneCommands.cpp and CommandDispatch.cpp. Include StageScene, SceneRetention, ComponentCommands, branch commands, persistence and EvaluatedSceneSnapshot.

1. Map each reusable operation to an engine API and each UI or document effect to a Composer caller. Start from the exact-type list in supportedComponent(), the owner check in addSceneComponent() and the guards in supportedProperty(). Record the reason for each guard before replacing it.
2. Specify the smallest registration extension that identifies editable application components and uses the existing reflected properties, factory, serialization and clone hooks. Define how read-only fields and setters with irreversible effects are excluded. Avoid parallel property lists and per-operation callback tables.
3. Trace CommandHistory, CommandTransaction, CommandQueue, Dispatcher and SceneRetention. Identify validation and resource ownership currently mixed into byte estimates. Review the public signatures, compatibility impact and version changes before implementation.
4. Identify the Composer startup and inspector hooks needed for optional project tools. Specify how a tool accesses a selected component through a project-owned C++ interface and submits a specialized command through the existing dispatcher.

## Acceptance and handoff

Record the API proposal and migration map. Trace the ordinary reflected workflow and the optional compiled editor extension separately. Obtain approval for concrete public API changes before implementing them.

Update [progress](../progress.md) with evidence and pending checks. Next [step 02](step_02.md).
