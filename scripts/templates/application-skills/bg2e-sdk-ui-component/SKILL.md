---
name: bg2e-sdk-ui-component
description: Create or extend C++ in-world UI components in a bg2e SDK application plugin. Use for 3D screens, dashboards, information panels or interactive consoles with user-specified widgets, layout and actions in Composer simulation and Player. Editor-only tools and window overlays use different APIs.
---

# Build a scene UI component

Work from the application root. Read the [panel contract](../../../sdk/doc/api/scene/UserInterfaceComponent.md)
and inspect `sdk/include/bg2e/scene/UserInterfaceComponent.hpp`. Use the installed SDK
headers for signatures. Links in the copied manual that start from the engine's
`lib/include/` correspond to `sdk/include/` here.

## Turn the request into widgets

Identify the requested controls, order, captions, units, defaults, ranges and
actions. Inspect existing plugin data sources and commands before introducing
state. Distinguish authored defaults, live readings and per-instance interaction
state. Ask about missing action targets when guessing would change gameplay.
Keep purely informational displays usable without an interaction station.

Use [the wrapper reference](../../../sdk/doc/api/ui/reference.md) and check the
matching headers under `sdk/include/bg2e/ui/`. Choose only the requested widgets.

| Need | Local guides |
| --- | --- |
| Captions, readouts, rows, spacing and alignment | [Text](../../../sdk/doc/api/ui/Text.md), [Layout](../../../sdk/doc/api/ui/Layout.md) |
| Buttons, toggles, sliders and numeric fields | [Button](../../../sdk/doc/api/ui/Button.md), [Numeric](../../../sdk/doc/api/ui/Numeric.md) |
| Editable strings, choices and lists | [Value](../../../sdk/doc/api/ui/Value.md), [SelectableList](../../../sdk/doc/api/ui/SelectableList.md) |
| Images and grouped controls | [Image](../../../sdk/doc/api/ui/Image.md), [Group](../../../sdk/doc/api/ui/Group.md) |

## Implement the panel

1. Inspect `plugin/src/ApplicationPlugin.cpp` and an existing component. Create
   the concrete type in `plugin/src/` deriving from `bg2e::scene::UserInterfaceComponent`.
   Give it a stable unique `BG2E_COMPONENT_TYPE_NAME` and a public default constructor.
   Keep the shared plugin entry point. Use the [component skill](../bg2e-sdk-component/SKILL.md)
   for the project's general registration workflow with the panel-specific base calls below.
2. Override the protected `void onDrawUI(bg2e::ui::LabelGenerator& label)`.
   The engine supplies the context, window, texture and input. Use public
   `bg2e::ui` wrappers only. Calling the base drawing callback adds the demo counter.
   Use [LabelGenerator](../../../sdk/doc/api/ui/LabelGenerator.md) for controls.
   Use `label(text, stableKey)` for dynamic captions or reordered rows, and
   `label("", stableKey)` for hidden captions. Use plain text for readouts.
3. Keep live state on the instance or the existing model. Draw can run in
   editor previews and can be skipped outside the camera frustum or update
   distance. Run timers and simulation logic in lifecycle callbacks. Use
   widget results to request actions. Defer graph changes as described in
   [safe scene updates](../../../sdk/doc/safe_update_scene.md).

For example, a panel with a float `_power` and a bool `_running` can use the
following callback. Replace the sample state and controls with the requested ones.

```cpp
void PumpPanel::onDrawUI(bg2e::ui::LabelGenerator& label)
{
    using namespace bg2e::ui;
    Text::text(_running ? "Pump running" : "Pump stopped");
    Numeric::sliderFloat(label("Power (%)", "power"), &_power, 0.0f, 100.0f);
    if (Button::button(label(_running ? "Stop" : "Start", "run")))
    {
        _running = !_running;
    }
}
```

## Preserve the panel contract

- Override `clone()` to return the derived type. In the derived copy constructor
  initialize `UserInterfaceComponent(other)` and copy authored settings. Reset
  transient state. The protected base copy gives the new panel independent
  geometry and widget IDs. Keep a default constructor when adding a copy constructor.
- In the registration helper, build `bg2e::reflection::TypeInfoBuilder<T> type(T::staticTypeName())`.
  Call `bg2e::scene::UserInterfaceComponent::registerProperties(type)` to expose
  width, height, pixels per unit, UI scale and update distance unless the design
  fixes those settings. Add custom fields once. Register through
  `registrar.registerEditableComponent<T>(type.build())` from the plugin's
  `registerComponents`. Follow [ComponentRegistrar](../../../sdk/doc/api/plugin/ComponentRegistrar.md)
  for file dependencies and [component editing](../../../sdk/doc/api/scene/ComponentEditing.md)
  for undo and redo.
- Inherit persistence for a panel with only base settings. For extra authored
  fields, extend `UserInterfaceComponent::serializeReferences(path)` and call
  `UserInterfaceComponent::deserialize(data, path)` before reading them. The
  inherited `serialize()` dispatches to `serializeReferences()`. Calling
  `serialize()` from that override would recurse. Preserve older scene defaults
  and keep runtime handles and generated textures out of saved data.

## Integrate and verify

Keep scene edits within the request. Explain how to attach the component to
its own node facing local +Z. Tune `uiScale` for readability and `pixelsPerUnit`
for texture resolution. Use [Layout](../../../sdk/doc/api/ui/Layout.md) measurements
for scaled text and buttons. A station can serve multiple screens. For mouse and
keyboard interaction, follow the [station API](../../../sdk/doc/api/scene/UIInteractionComponent.md)
and [Composer walkthrough](../../../sdk/doc/apps/composer/simulation.md#build-an-interaction-station).
Use the existing station when suitable. Interaction starts only in simulation.

Follow the project's build and verification instructions. Check the requested
layout in Composer, save and reopen settings, test two independent instances,
and exercise each action in simulation and Player. Check Escape restores player
control. Report the registered type, setup steps, checks run and any unverified
behavior or missing data bindings.
