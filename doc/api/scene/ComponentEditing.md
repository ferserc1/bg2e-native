# Editing application components

An application can add a component with ordinary editable settings entirely
in its plugin. Composer builds the inspector from reflection and submits changes
to the engine. Player loads the same module. The plugin supplies runtime
behavior, cloning and persistence.

## Register a setting

Inside the module's `Plugin::registerComponents`, use the stable type declared
by your default-constructible `scene::Component` subclass. Include
`<bg2e/plugin/ComponentRegistrar.hpp>` and `<bg2e/reflection/Builder.hpp>`.
For a component named Motor with a float getter and setter, registration is

```cpp
bg2e::reflection::TypeInfoBuilder<Motor> type(Motor::staticTypeName());
type.property("speed", &Motor::speed, &Motor::setSpeed).displayName("Speed");
registrar.registerEditableComponent<Motor>(type.build());
```

Keep the stable component ID and property names independent of display labels.
Register supporting types with the same [registrar](../plugin/ComponentRegistrar.md).
Ordinary `registerComponent` remains available for runtime components.
Supplying reflection alone does not opt a plugin into reversible editing.

A setter may clamp a number. It must accept the previous value again and
change only authored state. Expose observations with a getter alone. Put
gameplay in simulation callbacks such as `onTriggerEnter` and `onTriggerExit`.
Setting a trigger's target in the inspector must never activate that target.
Generic editing does not invoke reflected actions.

Close both hosts, build and deploy the module, then restart the hosts that
will use it. Discovery happens at startup. Check the module's registration
report if the type is absent. Keep modules and registry callbacks alive until
all scenes, commands and UI references have been released. See
[plugin lifetime](../plugin/unloading.md).

## Use the API outside Composer

Include [ComponentEditing.hpp](../../../lib/include/bg2e/scene/ComponentEditing.hpp)
and `<bg2e/app/CommandHistory.hpp>`. The following calls live in
`bg2e::scene::editing`. Use a stopped scene boundary. The host manages the
active document, generation, selection, redraw and safe resource retirement.

| Operation | Contract |
|---|---|
| `isEditableComponent(type)`, `editableType(type)` | Query an explicit opt-in. Metadata is borrowed. Hold a registry read lease and discard pointers before registry changes. |
| `supportsComponent(component)` | Check the concrete registered class or a supported built-in. Individual settings can still need specialized handling. |
| `createComponent(type)` | Construct a detached instance through the factory. Missing and runtime-only application types fail before attachment. |
| `editMembership(node, original, replacement)` | Pass null original to add or null replacement to remove. A replacement must match the original type. Undo reattaches the same instance and restores ordering. |
| `cloneComponent(source)`, `cloneBranch(root)` | Produce detached copies. A clone must be independent and preserve its concrete type. Branch copies receive fresh node IDs. |
| `validateBranch(root)` | Check the whole subtree before structural editing. Invalid descendants can reject the operation. |
| `editNodes(operation, targets, destination, replaced)` | Use `NodeEdit::Insert`, `Remove`, `Reparent` or `Replace`. Removal needs no destination. Replacement takes one candidate and the original. Replay checks sibling placement. |
| `validateProperty(component, edit)` | Read and validate without calling the setter. An empty optional means the proposal passed. |
| `editProperty(target, edit)` | Return a transaction usable as a discrete command or a sequence of previews. |

Factories can throw during preparation. Check command results before advancing.
For example, given an attached `std::shared_ptr<bg2e::scene::Component>` named
`motor`, a discrete edit at the initial document generation looks like this

```cpp
using namespace bg2e::scene::editing;
auto history = bg2e::app::CommandHistory::entriesOnly(5, {}, {});
PropertyEdit speed{
    {{motor->typeName(), "speed", {}, false}},
    bg2e::reflection::PropertyType::Float, 90.0f
};
auto result = history->execute(editProperty(motor, speed));
```

Keep the history for the lifetime of the document. For a drag, call
`beginTransaction(editProperty(motor, speed))` once on the history. Pass a
complete `PropertyEdit` to each `updateTransaction`. Keep the target, owner
types, property names, subtype keys, derived-view flags and declared type
fixed. Supply the getter's exact storage type, including `float` for Float,
`std::string` for String and `int64_t` for Enum. A read-only parent blocks
nested writes. Whole objects and resource replacements need dedicated editors.

A failed write attempts to restore the previous preview. Cancel an active
interaction with `cancelTransaction()` to restore the baseline. A changed
`commitTransaction()` adds one entry. Redo uses the value read back after
normalization. A fault means recovery could not be guaranteed. Stop editing
and recover the document. See [CommandHistory](../app/CommandHistory.md)
and the [standalone host example](../../../examples/tutorials/plugins/src/main.cpp).

## Clone, save and simulate

- Implement `clone()` in the plugin. Copy authored settings into a detached
  instance, reset transient runtime state and avoid sharing mutable data.
  The engine preserves priority and the serialization flag.
- Implement `serializeReferences()` and `deserialize()` in the plugin.
  Write the registered `type`, common fields and authored values. Read common
  fields and supply defaults for missing settings. Keep parsing graphics-free.
  The tutorial Rotation deliberately skips saving and cannot prove persistence.
- Node IDs persist across reloads and Composer simulation. Use
  [`Scene::findTarget(uuid)`](Scene.md#find-a-node-by-uuid) on the component's
  current scene. Duplication and Composer import assign new
  node IDs but leave string settings unchanged. Check target fields after
  either operation, especially when the original nodes are still present.
  A trigger with a string `target` may still point to the original lamp
  after import. [Copy the new ID and update the field](../../apps/draw_composer.md#node-ids-and-imported-references).
  Cache runtime references only for the lifetime of the active tree.
- Composer checks nested component types before opening or importing a scene.
  Restore the provider module and restart if a type is missing. A failed
  serializer or mismatched type blocks document replacement. Public
  [recovery IO](../db/SceneReferences.md) retains its own partial-save rules.
- Simulation uses an isolated graph with evaluated renderables. Stop returns
  to the authored scene. For Player, place a saved `bg2e::scene` document
  and its resources together, for example `default/default.json`, with a root
  containing an enabled camera. Set defaultSimulationScene to the folder
  name in [scene-config.json](Scene.md#startup-scenes).

## Composer history and optional tools

[Dispatcher.cpp](../../../apps/bg2e_composer/src/command/Dispatcher.cpp)
sets `maxHistoryCommands = 5` in the constructor. The permitted range is
1–10. A successful new entry beyond the limit evicts the oldest one.
Composer uses entries-only history. Selection history follows its preference.
Changing the limit requires rebuilding Composer.

The default `registerProjectTools(ProjectTools&)` is empty. Compiled tools
run after the normal inspector. Use the callback's scoped submit function
to dispatch a reversible command with its boundary and effects. Recheck the
shared interface on replay. See the [interface and dispatch example](../../architecture/command-memento/composer-scene-and-components.md#application-components-and-project-tools).

| Change | Rebuild and deploy |
|---|---|
| Scene values or assets | Save and reload content. No compilation required. |
| Ordinary component, reflection or behavior | Application module only. Restart both hosts before testing the change. |
| Editor tool implementation or history limit | Composer only. |
| Shared interface used by a tool and its implementing module | Rebuild both together. Rebuild any other direct header consumers. Player normally has no editor dependency. |
