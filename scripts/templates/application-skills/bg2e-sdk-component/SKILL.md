---
name: bg2e-sdk-component
description: Create or extend C++ scene components in a bg2e application plugin, including Composer reflection, scene persistence, registration and simulation in Player.
---

# Implement a bg2e application component

For an in-world screen or control panel, follow the [UI component skill](../bg2e-sdk-ui-component/SKILL.md) for the panel base class, drawing callback, cloning and persistence. The direct `Component` examples below apply to ordinary scene behaviors.

Resolve paths from the application root. Inspect `plugin/src/ApplicationPlugin.cpp` and an existing component. The starter `AxisRotateComponent.hpp` and `.cpp` show the complete pattern. If the project has replaced them, use `sdk/doc/sdk_quickstart_part_1.md` and verify signatures in `sdk/include/bg2e/`.

1. Define the component under `plugin/src/` using `bg2e::scene::Component` and a unique, stable `BG2E_COMPONENT_TYPE_NAME`. Preserve existing type names, property keys and enum values used by saved scenes. Keep configuration separate from active timers, handles and cached node pointers.
2. Build reflection metadata with `bg2e::reflection::TypeInfoBuilder<T>`. Bind getters and setters, label units, and expose enum choices with `enumValue`. Validate values in setters so scene loading follows the same rules as the inspector. Use `registerEditableComponent<T>(type.build())` for undoable settings. Call the registration helper from the existing `registerComponents` alongside other registrations. Keep the existing plugin entry point.
3. Implement `clone()` for independent simulation copies. Transfer authored settings and common flags. Initialize runtime state afresh. Start serialization with `Component::serialize(path)`, call `deserializeCommon(data)` on read, and handle missing fields in older scenes. Check `serializeReferences` for reference-preserving saves. Only call `declareNoFileDependencies` after successful registration and when every supported serialized form is free of file references. See `sdk/doc/api/plugin/ComponentRegistrar.md` and `sdk/doc/api/scene/ComponentEditing.md`.
4. Report missing prerequisites through `collectDependencyIssues` when appropriate. Keep gameplay in simulation callbacks, guard input outside playback and release transient state on stop or removal. For graph mutations consult `sdk/doc/safe_update_scene.md`. For library spawning see `sdk/doc/tutorials/sdk/ClickLauncher.hpp` and part 3 of the quickstart. Use a catalog ID path and handle failed resolution.
5. Follow the build workflow in the root README. Verify registration in Composer, edit and undo a property, save and reopen the scene, then simulate twice to check state reset. Test the saved result in Player. For components with dependencies, also exercise a missing target. Report which checks ran.
