# Composer step 01 — Component editing review

2026-12-16. Approved design. See the handoff for implementation status. See [step 01](step_01.md)
and [progress](../progress.md). The user confirmed that the plugin owns
`clone()`, `serializeReferences()` and `deserialize()`. Ask before changing
the plugin-only workflow or adding author obligations.

## Ordinary application plugin

A component derives from `scene::Component`, declares its stable type, implements
runtime behavior, supplies its normal scene IO and returns a detached independent
clone. Declare properties once with `reflection::TypeInfoBuilder<T>`. Change
only the registration call to `registrar.registerEditableComponent<T>(type.build())`.
The plugin has no dependency on Composer, the UI, commands, mementos or budgeting.
A second type ships by rebuilding the module and restarting the hosts. Composer
and Player load the same registration at startup. Keep shutdown ordering, reader
leases and the engine's existing dynamic plugin safeguards.

For a light trigger the writable fields can be a string target ID, a boolean
and a numeric setting. Their setters change authored state only. The trigger
looks up the target in its runtime scene on enter/exit. Getter-only observations
stay read-only. Expose gameplay operations as behavior outside writable
reflection. An arbitrary C++ setter cannot be analyzed for irreversible effects.
Opting in promises reversible, deterministic setting changes with no external
effects. Never invoke reflected actions through the generic property command.

## Step 02 — Approved public signatures

Add under the existing public include tree and export non-template functions
with BG2E_API. These signatures are implemented in step 02.

```cpp
// plugin/ComponentRegistrar.hpp, inside ComponentRegistrar
template<class T>
Result registerEditableComponent(reflection::TypeInfo metadata);

// scene/ComponentEditing.hpp
namespace bg2e::scene::editing {
struct PropertySegment {
    std::string ownerType;
    std::string property;
    std::string subtypeKey;
    bool subtypeObject = false;
};
using PropertyPath = std::vector<PropertySegment>;

struct PropertyEdit {
    PropertyPath path;
    reflection::PropertyType type;
    std::any proposed;
};

bool isEditableComponent(const std::string& type);
bool supportsComponent(const Component& component);
const reflection::TypeInfo* editableType(const std::string& type);
std::optional<std::string> validateProperty(Component& component,
    const PropertyEdit& edit);
}
```

- The typed opt-in mirrors the existing default constructor registration and
  supplies an exact concrete type check. Keep both registerComponent overloads
  and registerReflection intact. No additional public registry mutation API.
  Use the existing registrar's module acceptance check, stable name, factory,
  duplicate reporting, owner ID and rollback. Validate unique nonempty names,
  matching root type and supported accessor shapes. Getter-only fields are valid.
  Reject inconsistent metadata before publication. Keep the marker private to
  the owned registration and remove it on rollback, type removal or unload.
  Verify both registry owners internally. A runtime registration with metadata
  alone never opts in. Do not construct components at registration.
- isEditableComponent queries opted-in application types. editableType returns
  their borrowed metadata or null. Use the existing registry lease and discard
  pointers on mutation. supportsComponent additionally recognizes the exact
  supported built-ins below. Validate actual factory output and concrete type
  before using type-erased accessors, including adjusted object addresses when
  implementing additional C++ interfaces.
- Iterate existing TypeInfo properties for discovery. validateProperty returns
  no value on success or an owned reason identifying the failed field. Use the
  same private resolver for validation, capture and replay. It checks depth,
  owner type, every mutable hop, active subtype, terminal getter/setter,
  exact declared and std::any storage types, and finite numeric values.
  Support Bool, Int, UInt, Float, Double, String and registered Enum choices.
  Keep typed vector/color and specialized built-in paths working. Treat target
  IDs as strings. Unsupported resources, actions and replacement operations
  cannot silently fall back to live setters.
- Keep existing ui::ReflectionWidget signatures and intent types for source
  and ABI compatibility. Convert at the UI boundary. Extract the resolver
  from ReflectionWidget.cpp to engine-private code shared by the widget and
  scene editing. No UI, graphics context or Composer dependency for validation.
  Include the public header in scene/all.hpp. Test the API without drawing.

### Registration evidence and probe

ComponentRegistrar.cpp already removes a factory if owned reflection fails.
TypeRegistry::registerOwnedType checks owner and identity but does not validate
each property. ComponentFactoryRegistry::createDefault returns the factory
result unchecked. The deserialization overload separately verifies detachment
and stable type. Keep those checks independent.

Use examples/tutorials/plugins/plugin/RotationComponent.cpp as a registration
fixture for speed and axis, excluding toggleRotation. Its constructor explicitly
sets ignoreSerialization(true). It cannot demonstrate a save round-trip.
ReflectionSamplesComponent.cpp has a getter-only description. Exercise ordinary
registration, opt-in, duplicates, wrong metadata, read-only and stale paths in
isolated test registrations without changing tutorial persistence semantics.

## Migration map and guard inventory

Paths below are relative to apps/bg2e_composer/src unless qualified.

| Current source | Engine responsibility | Composer responsibility |
|---|---|---|
| lib/src/bg2e/ui/ComponentInspector.cpp, workspaces/scene/SceneEditor.cpp | Keep the generic inspector, factory/reflection discovery, duplicate suppression and compatibility issues. | Bind add/remove/fix to the selected node. Present runtime-only entries as unavailable for reversible edits. Keep standalone inspector behavior. |
| workspaces/scene/EditorTools.cpp, SceneCommands.cpp | Resolve an owned intent, compare and restore values. | Bind weak document generation, phase and interaction ID. Keep fill-light exception, environment image routing, Volume and explicit reset actions. |
| SceneStructure.cpp, command/component/ComponentCommands.cpp | Construct detached instances, validate membership and restore exact order through Node::setComponentsOrdered. | Supply text defaults, stage camera projection, resident drawable choice, resource loading boundary, selection and gizmo refresh. |
| command/scene/StructureCommands.cpp, ImportCommand.cpp, ReplaceDrawable.cpp | Validate every affected branch, deduplicate nested targets, preserve sibling positions through Node::setChildLists and retain originals. | Coordinate imports, authored transfers, document references, selection and specialized drawable publication. |
| StageScene.cpp, command/SceneRetention.cpp | Own detached objects, registry leases, cache uses and independent resource lifetime. | Track resident versus detached state, stage editing snapshots, retirement and safe renderer cleanup. |
| CommandDispatch.cpp, command/Dispatcher.cpp | History, queue, reversible operations and transaction recovery. | Check generation, stage membership and simulation state, schedule safe boundaries, invalidate scene, redraw and publish dirty state. |
| lib/src/bg2e/scene/Node.cpp, ComponentFactoryRegistry.cpp | Use stable type, scene IO, independent clones and supported reference remapping. | Reject incomplete editable documents before publication or overwrite. |
| EvaluatedSceneSnapshot.cpp, SimulationLifecycle.cpp, SimulationSession.cpp | Share component clone validation. | Use evaluated outputs, remap preview camera/player, run and stop the isolated scene, preserve authored history. |

### Why the guards exist

1. SceneRetention::supportedComponent uses exact RTTI to avoid assuming a derived
   implementation has its base's ownership and restoration semantics. The list
   is Transform, Drawable, DrawableInstance, Text, TextFont, Trigger, Collider,
   RigidBody, CharacterController, PlayerController, FirstPersonController,
   PhysicsDomain, Camera, Light, EnvironmentCapture, Environment, OrbitCamera,
   PolarTransformController, FixedScaleTransformController, InputChainJoint,
   OutputChainJoint, Selectable and Gizmo (each with the Component suffix).
   Extend by verified opt-in only. Preserve GeometryBuilder's node exception,
   physics coexistence and protection of builder-generated collider output.
2. addSceneComponent rejects every nonzero factory owner before construction
   because restoration was unknown. Replace that test only for opted-in types.
   Retain null, wrong type, attached result and duplicate checks. Keep Text
   versus Drawable compatibility warnings selectable, as the inspector intends.
3. supportedProperty excludes unsupported components, drawable render resources,
   empty paths and nonfinite proposals. Environment allows only top-level
   skyboxBlur, skyboxVisible, skyHorizonColor, skyZenithColor and groundColor.
   Images require resource retention. Cameras require a known perspective,
   optical or orthographic projection and matching replacement key. Reject
   whole object, polymorphic replacement and resource writes outside dedicated
   adapters. The Path exception is EnvironmentCapture. Transform edits need
   an owner, supported siblings (GeometryBuilder exception) and no orbit,
   polar or fixed-scale writer. Preserve matrix, orbit pose and projection
   snapshots for coupled properties. Validate path identity again on update.
4. Node::clone already verifies independent, detached, exact-type clones and
   preserves priority and ignoreSerialization. It allocates new node IDs.
   Do not rewrite arbitrary string values as references. Use existing explicit
   reference semantics where available. Plugin IO owns defaults and target IDs.
   Node::deserializeTree currently skips a missing factory. serializeReferences
   can skip invalid output. Preflight required scene types and verify emitted
   records for serializable components before replacing an editable document
   or file. Keep permissive runtime-only loading unchanged. Report the failing
   node and stable type.
5. The simulation snapshot skips authoring helpers, geometry builders and
   already copied renderables. Preserve the evaluated drawable path. Reuse
   the isolated clone check for the other components. Never simulate in the
   authored scene or dispatch gameplay callbacks from an inspector setter.

## Step 03 — History proposal

```cpp
// app/CommandHistory.hpp, inside CommandHistory
static std::unique_ptr<CommandHistory> entriesOnly(
    size_t entries, CommandPreferenceResolver preferences,
    std::shared_ptr<CommandReleaseSink> release);

// Existing virtual slots in Command and CommandTransaction respectively
virtual CommandMemory memory() const;
virtual CommandMemory memoryForUpdate(const std::any& value) const;
```

Keep the existing constructor, CommandHistoryLimits layout, release signature,
queue and transaction interfaces. Change the two pure virtual estimates to
out-of-line defaults that throw a clear logic_error when requested. A byte-limited
history must still reject commands lacking estimates. Existing estimates and
the default 256 entries / 1 GiB policy remain active there. Count-only histories
never call either method. Reject zero entries, keep the mode fixed, use only
the entries field in setLimits and report zero measured bytes in retainedBytes.
The Composer Dispatcher uses one constexpr value of five with a 1–10 static
assertion for every document. Preserve the selection preference resolver.

- CommandQueue::enqueue and enqueueBegin prepare reservations before scheduling.
  CommandHistory::prepare, estimate refresh and updateTransaction currently
  call the estimate hooks. Bypass byte work at all three points and in fit,
  commit, replay and release. Reserve storage before mutation. Keep the redo
  tail and oldest applied entries until a successful changed commit. Branch
  by discarding redo first, then evict the oldest applied entries. Preserve
  saved-state identity, cancellation, generation checks and fault recovery.
- Move EditProperty path, subtype, type and finiteness checks into admission
  and update before setters. Drop the 4096-character draft limit and size
  padding. Retain material interaction's discrete-resource restriction.
  Remove text/font and geometry growth estimates. Replace requireSupportedTree's
  nodeBytes traversal with explicit recursive checks for unsupported nodes,
  components, projections, environment ownership and geometry consistency.
  Remove arithmetic overflow and format-size restrictions used only for sizing.
- Keep command-owned leases independent of CommandMemory. Release still takes
  ownership of each command with empty accounting data in count-only mode.
  Dispatcher::Retirement currently infers resourcesPending from memory.resources.
  Store a retirement flag on the preallocated Envelope at submission, including
  prepared publications. Defer retained-resource and conservative envelopes
  until the safe graphics boundary. Audit CPU paths for resource ownership.
  Preserve the intrusive queue, StageScene retention deduplication, detached
  cleanup and drawable/cache lease release. No allocations in the release sink.

## Steps 04–05 — Reusable command proposal

In scene/ComponentEditing.hpp under bg2e::scene::editing, with implementation
and mementos private to the engine, expose the following factories.

```cpp
enum class NodeEdit { Insert, Remove, Reparent, Replace };

std::shared_ptr<Component> createComponent(const std::string& type);
std::shared_ptr<Component> cloneComponent(const Component& source);
std::shared_ptr<Node> cloneBranch(const Node& source);
void validateBranch(const Node& root);

std::unique_ptr<app::Command> editMembership(
    std::weak_ptr<Node> node, std::shared_ptr<Component> original,
    std::shared_ptr<Component> replacement);
std::unique_ptr<app::Command> editNodes(
    NodeEdit operation, std::vector<std::shared_ptr<Node>> targets,
    std::weak_ptr<Node> destination, std::shared_ptr<Node> replaced);
std::unique_ptr<app::CommandTransaction> editProperty(
    std::weak_ptr<Component> target, PropertyEdit edit);
```

Use these commands with an entries-only history. Factory/preflight errors
identify the failing type before publication. Execute/undo/redo return the
existing CommandResult. Membership accepts null original for addition or null
replacement for removal. Reject both null. Branch replacement requires one
candidate and an original. Removed objects remain owned by commands, separately
from independent copies. Validate exact membership and placement before replay.
Restore the previous state on throwing hooks and fault on failed restoration.

The property transaction accepts a PropertyEdit in updateTransaction's std::any.
Freeze the path and target identity, capture the initial owned value once,
preview through the setter and read back normalized state. Cancel restores
the initial value. Commit records one change and redo restores the recorded
result. Reject stale or read-only edits without mutation. Preserve dedicated
built-in handling for coupled state and resources. Composer wraps these
operations with stage and selection snapshots, document checks and effects.
No project-written wrappers are needed.

## Step 06 — Optional compiled tools

Keep this extension local to Composer. Proposed startup function
`void registerProjectTools(ProjectTools& tools)` defaults to an empty
implementation. Call once during EditorUi setup. Keep any action definitions
under src/actions in bg2e_composer::actions and register through ActionRegistry
before Window and before toolbar configuration. Preserve About as the last
Window entry. No runtime editor plugin discovery.

Proposed Composer-only surface in namespace bg2e_composer

```cpp
using SubmitToolCommand = std::function<bg2e::app::CommandResult(
    std::unique_ptr<bg2e::app::Command>, command::Boundary, command::Effects)>;
using ComponentTool = std::function<void(
    const std::shared_ptr<bg2e::scene::Component>&, const SubmitToolCommand&)>;
// Inside ProjectTools
void addComponentTool(ComponentTool tool);
```

SceneWorkspace::drawSceneEditor draws optional tools after the normal inspector
for components of the selected node, alongside drawTextEditors. Setting
onDrawComponent would replace standard reflection because the inspector
continues immediately after that callback. The tool uses
`dynamic_cast<ProjectInterface*>(component.get())` from a shared project
header, disabling its operation when absent. Never link the concrete plugin
class into the editor. Submit through a scoped closure that captures weak
targets and generation, rechecks attachment and simulation state, and calls
Dispatcher::submit with validity, boundary and effects. The specialized command
owns reversible state and rechecks the interface on replay. Player does not
compile this hook. The ordinary plugin path never calls it.

## Compatibility and release decision

The user approved the API with an [implementation freeze](../summary.md#version-freeze-during-implementation).
No version changes in Composer. Final validation uses engine **4.0.0**, SDK
**1.0.0** and plugin API **1.1.0** after all implementation phases. Preserve
contract major 1, exact SDK comparison, descriptor, existing virtual slots,
public layouts and ABI ID. Verify exports and actual layout before release.
If implementation requires an incompatible layout, behavior change or new
plugin obligation, stop for review before changing it. Keep the phase 1
rebuild requirement. No scene format change is requested. New scenes with
application data require their provider module.

API approved on 2026-12-16. No CMake, engine, host, module or version changes belong
to this review step. Subsequent implementation checks remain in steps 02–07.
