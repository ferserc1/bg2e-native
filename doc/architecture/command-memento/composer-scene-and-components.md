# Composer scene and components

## Structural retention

The engine exposes [structural editing](../../../lib/include/bg2e/scene/ComponentEditing.hpp)
through `editMembership` and `editNodes`. Composer coordinates document
generation, selection, scene references and physics transfers around them.
A node owns child nodes and components in ordered collections. `NodeEdit`
operations insert/remove/reparent/replace while retaining the exact removed
instances and original placement. `SceneRetention` supplies shared leases and
native resource checks. Undo restores the same object identities and sibling or
component ordering; it does not deserialize a lookalike. New document
generation invalidates commands targeting the old graph.

Component removal has the same detached-versus-destroyed distinction. Detached
objects remain alive through the command and stage retention pool, then are
released only after history no longer references them and native work drains.
Plugins opt in through editable registration. Runtime-only plugin components
reject structural edits. Duplication uses the component's own `clone()`.
String properties have no reference semantics and are copied as supplied.

`addSceneComponent` and `EditMembership` must not check compatibility or
reject an addition because two components conflict. Keep ownership, duplicate
type and history checks separate. After attachment, the component declares
the [issue](../../api/scene/ComponentIssues.md) and the inspector displays
the warning and resolution hint in that component's section.

## Scalar property and selection

`RenameNode`, `SetNodeEnabled`, metadata and reflected component-property
commands retain typed before/after values. They resolve weak identity and current
membership for each operation rather than holding a raw property pointer.
For ordinary inspector edits Composer converts UI intents into
`scene::editing::PropertyEdit` values and delegates to `editProperty`.
The engine freezes the path and component identity, captures the baseline
at begin and reads back the normalized value after each setter. Cancellation
restores the baseline. Commit records one entry for a changed interaction.
Replay checks the current value and attachment before writing.
The [plugin tutorial](../../../examples/tutorials/plugins/src/main.cpp)
uses the same transaction outside Composer.

Composer validates the document, refreshes the viewport and restores the
stage if a preview fails. Matrix edits, projection replacement, orbit reset
and resource operations keep their specialized snapshots. Editing trigger
settings does not dispatch simulation events. See
[continuous interactions](continuous-interactions.md).

Selection history uses `SetSelection`; its policy is `UserPreference`, impact
`None`, and preference defaults off. Toggling preference changes future
admission only. Existing entries remain, and selection does not mark the scene
dirty.

The actual selection command's member initializer makes the policy explicit:

```cpp
_info{"Select scene objects", "selection",
    CommandHistoryPolicy::UserPreference, CommandDocumentImpact::None};
```

This excerpt is from [`SelectionCommands.hpp`](../../../apps/bg2e_composer/src/command/scene/SelectionCommands.hpp),
not a standalone class. The command captures before/after `SelectionState` and
restores it through the selection manager.

## Active references and replacement

`SetSceneChoice` records the configured camera or initial player, including the distinction between automatic selection and explicitly starting without a player. Changing the runtime player leaves document history untouched.

Commands snapshot and restore selection plus the configured camera, player, environment,
floor/fill-light and child-list relationships where applicable. Replace keeps
the old branch while publishing the candidate at the same slot. Publication
validates enabled-camera and light-count constraints and refreshes scene
references atomically. A stale destination or unsupported custom object rejects
before publication. If compensating a partially completed external publication
fails, the document history faults rather than reporting a successful undo.

Composer rejects unsupported native resources, including acceleration structures,
before publication. The stage retains supported resources until retirement.

## Physics edits

[ComponentCommands](../../../apps/bg2e_composer/src/command/component/ComponentCommands.cpp) delegates authored membership to the engine. [SceneRetention](../../../apps/bg2e_composer/src/command/SceneRetention.cpp) checks retained components and baked surfaces. Reflected settings use the property command path. A continuous interaction previews values, restores the initial value on cancel and commits one change on acceptance. [TransformInteractions](../../../apps/bg2e_composer/src/TransformInteractions.cpp) admits the built-in physics components for matrix edits.

For a rigid body reparent between domains, [StructureCommands](../../../apps/bg2e_composer/src/command/scene/StructureCommands.cpp) records [AuthoredTransfer](../../../apps/bg2e_composer/src/DomainTransfer.hpp) with the hierarchy operation. Replay restores parentage, transform membership (including an initially absent transform), local matrix and both initial velocities. The next preview builds fresh handles. See [runtime transfers](../physics.md#transfers).

## Application components and project tools

Composer checks component records before constructing a scene for opening or
import. Missing factories, duplicate types and malformed records identify the
affected node. The internal editable save path verifies each non-ignored
component's actual serialized type inside the resource publication boundary.
An invalid record aborts publication. Public recovery saves and permissive
runtime loading retain their existing behavior.

The [project tool hook](../../../apps/bg2e_composer/src/ProjectTools.hpp)
is empty in the stock editor. A generated project replaces the empty
registration translation unit with its own editor source. Ordinary reflected
settings require no hook. For a specialized tool, expose the capability in
a project-owned shared header, for example

```cpp
namespace project {
struct TravelControl {
    virtual ~TravelControl() = default;
    virtual float travel() const = 0;
    virtual void setTravel(float distance) = 0;
};
}
```

The module's component publicly implements the interface. Only the editor
includes the specialized command. A registration body can use the following
pattern with the project's own ResetTravel command.

```cpp
tools.addComponentTool([](const auto& component, const SubmitToolCommand& submit)
{
    auto* travel = dynamic_cast<project::TravelControl*>(component.get());
    bg2e::ui::Group::beginDisabled(!travel);
    const bool reset = bg2e::ui::Button::button("Reset travel");
    bg2e::ui::Group::endDisabled();
    if (travel && reset)
    {
        submit(std::make_unique<ResetTravel>(component), command::Boundary::CpuValue,
            {.renderHistories = true, .tools = true});
    }
});
```

Submit during the callback. ResetTravel must keep a weak component, repeat
the interface cast for execution and replay, and capture the original and
normalized final values. Selection gates submission. Subsequent undo and redo
check the document generation and original attachment independently of the
current selection. Player uses the module without the editor hook.
