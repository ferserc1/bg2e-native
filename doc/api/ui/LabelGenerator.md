# LabelGenerator

[Public header](../../../lib/include/bg2e/ui/LabelGenerator.hpp) · [Widget groups](Group.md#identifier-management) · [Panel callbacks](../scene/UserInterfaceComponent.md#c-customization)

`bg2e::ui::LabelGenerator` builds a string for any wrapper that takes an
ImGui widget label. In `onDrawUI`, use the supplied reference for the duration
of that call. The engine starts a fresh sequence with the panel's prefix on
each draw. In a regular window, manage the generator yourself.

## Repeated captions

Include `<bg2e/ui/LabelGenerator.hpp>` and create a generator with a stable,
distinct prefix for each panel. Use simple identifiers without hash marks for
prefixes and keys. Pass plain captions to the generator and use the text
wrapper directly for informational text.

```cpp
bg2e::ui::LabelGenerator label("ui_1");
bg2e::ui::Button::button(label("Power"));          // Power##ui_1-ctrl_1
bg2e::ui::Button::button(label("Power"));          // Power##ui_1-ctrl_2
bg2e::ui::Button::checkBox(label("", "auto"), &automaticMode);
```

Calling `label()` generates an automatic ID with no visible caption.
Recreate the generator each frame or call `reset()` before drawing the panel.
Automatic IDs repeat when the captions and call order repeat.

## Stable keys

Use `label(text, key)` for dynamic captions or controls that can move or
disappear. The key must be unique within the panel. For example,
`label("", "auto")` and `label("Automatic", "auto")` both use the same
`###ui_1-key_auto` suffix. Keyed calls leave the automatic counter unchanged.

For example, the same control can change its caption each frame.

```cpp
if (bg2e::ui::Button::button(label(running ? "Stop" : "Start", "motor")))
{
    running = !running;
}
```

Choose keys from persistent object identifiers for sortable lists.
`reset()` restarts only the automatic sequence at 1. Calling it between
two groups in the same ID scope can create duplicate IDs.
