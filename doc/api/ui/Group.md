# Group

**Header:** `<bg2e/ui/Group.hpp>`
**Namespace:** `bg2e::ui`

Static-only scoped helpers that group widgets or modify the state of a group
of subsequent widgets. All members are begin/end or push/pop pairs (except
`collapsingHeader`, which is self-closing).

```cpp
class BG2E_API Group {
public:
    // Collapsible scopes
    static bool beginTree(const std::string& label);
    static void endTree();
    static bool collapsingHeader(const std::string& title, bool visible = true, bool allowOverlap = false);

    // Group enable/disable
    static void beginDisabled(bool disabled = true);
    static void endDisabled();

    // ID stack
    static void pushId(int id);
    static void popId();
};
```

---

## Collapsible scopes

- `collapsingHeader(title, visible, allowOverlap)` is a self-closing section: it returns
  `true` while expanded, and you do **not** pair it with an end call. When
  `visible` is `true` it starts open. Set `allowOverlap` to `true` when you draw
  widgets on top of the header row (via `Layout::sameLine`), so those widgets
  receive mouse clicks instead of the header.
- `beginTree(label)` / `endTree()` are the paired form: if `beginTree` returns
  `true` you **must** call `endTree()` after drawing the children (and skip it
  entirely if it returned `false`).

```cpp
if (Group::collapsingHeader("Transform")) {   // no matching end
    drawTransformFields();
}
```

---

## Group disable

`beginDisabled(flag)` greys out and blocks everything until `endDisabled()`
(unconditional pairing). Reflection widgets and inspectors use it to present
read-only values as visible-but-inactive controls rather than hiding them.
The `disabled` argument of the [`Button`](Button.md) controls wraps a single
control in a `beginDisabled()/endDisabled()` pair.

---

## Identifier management

Within the current ID scope, ImGui uses the full widget label for identity.
In `"OK##dialog1"`, only `OK` is visible. Changing `OK` changes the ID.
In `"OK###dialog1"`, the ID stays stable when the visible caption changes.
Use `Group::pushId()` and `Group::popId()` to scope a whole group of widgets.

### LabelGenerator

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

Use `label(text, key)` for dynamic captions or controls that can move or
disappear. The key must be unique within the panel. For example,
`label("", "auto")` and `label("Automatic", "auto")` both use the same
`###ui_1-key_auto` suffix. Keyed calls leave the automatic counter unchanged.

---

## See also

- [Layout](Layout.md) — placement helpers.
- [Button](Button.md) — controls commonly wrapped by these scopes.
- [reference.md — Group](reference.md#group)
