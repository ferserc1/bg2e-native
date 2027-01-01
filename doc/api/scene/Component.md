# Writing a scene component

A component gives a node a capability. A Transform supplies a local matrix, a Camera supplies a viewpoint, and a behavior can move the same node by changing its Transform. The node owns all three. A behavior can work without a renderer, without a rigid body and even without a physics domain.

This guide follows [Component.hpp](../../../lib/include/bg2e/scene/Component.hpp) and ends with a complete **Axis Motion** component for Composer and Player. It spins and bobs an object, offers an editor preview and explains a missing Transform in the inspector.

If you are following Workshop, start with the template's
[Axis Rotate walkthrough](../../sdk_quickstart_part_1.md#7-animate-a-workshop-sign).
The extended example below has a separate type ID and adds optional
edit-time preview. It is independent of the SDK quickstart.

1. [Choose the right callback](#choose-the-right-callback)
2. [Ownership and access to the graph](#ownership-and-access-to-the-graph)
3. [Scene updates and simulation](#scene-updates-and-simulation)
4. [Input and triggers](#input-and-triggers)
5. [Cloning, saving and loading](#cloning-saving-and-loading)
6. [Dependencies and the Composer inspector](#dependencies-and-the-composer-inspector)
7. [Identity, registration and reflection](#identity-registration-and-reflection)
8. [Workshop: animate a node](#workshop-animate-a-node)

## Choose the right callback

Start by asking who should drive the work. A node can be attached for the entire editing session, visited repeatedly by the renderer and simulated for only a few seconds. These are separate lifetimes.

| What you want to do | Where to do it |
|---|---|
| Establish defaults before there is a node | Constructor |
| Connect to an owner and disconnect from it | `didAddToNode`, `willRemoveFromNode` |
| Adjust a projection when the viewport changes | `resizeViewport` |
| Evaluate ordinary animation before other updates on this node | `animate` |
| Maintain a derived value or provide a live editor preview | `update` |
| Initialize and release per-session state | `simulationStarted`, `simulationStopped` |
| Advance visual gameplay once per running scene frame | `simulationUpdate` |
| Submit controller intent, then read the solved pose | `beforePhysicsStep`, `afterPhysicsStep` |
| Receive solid impacts | `onCollisionEnter` |
| Receive node broadcasts | `onTriggerEnter`, `onTriggerExit` |
| Track a component's own sensor | [TriggerBaseComponent](TriggerBaseComponent.md) callbacks `onSensorEnter`, `onSensorExit` |
| Draw widgets on a physical screen | [UserInterfaceComponent](UserInterfaceComponent.md) callback `onDrawUI` |
| Respond to devices and reset held input | Keyboard, mouse, capture and focus callbacks |
| Explain an invalid setup | `checkCompatibility`, `collectDependencyIssues` |
| Duplicate, persist or realize the component | `clone`, `serialize`, `serializeReferences`, `deserialize`, `loadResources` |

**Minimum C++ contract.** Only `typeName() const` and `clone() const` are pure virtual. The event callbacks default to doing nothing. A class that compiles can still fail when someone saves a scene, duplicates a node or starts Composer simulation. For an editable, persistent behavior, implement the copy and data contracts below and register the component for editing. Override only the events that contribute to its behavior.

## Ownership and access to the graph

### Attachment is independent of playback

Use the four protected virtual functions to observe changes of ownership. All take a `bg2e::scene::Node*` and return `void`. The argument identifies the node involved even when `ownerNode()` is null.

| Callback | State at the call | Typical use |
|---|---|---|
| `willAddToNode(node)` | The new owner has yet to be assigned | Inspect the destination, clear stale local state |
| `didAddToNode(node)` | The component is attached and discoverable | Subscribe to owner events or mark a cache dirty |
| `willRemoveFromNode(node)` | The old owner is still available | Unsubscribe while the old association exists |
| `didRemoveFromNode(node)` | The owner pointer has been cleared | Discard cached references or notify a separate observer |

For example, a component that caches a local pose can mark it invalid in `didAddToNode` and drop its weak Transform reference in `didRemoveFromNode`. Resolve the Transform again when it is needed. A loader or user might add it later. Starting simulation on an already assembled scene need not produce another attachment event. Keep unconditional resource cleanup in destructors or RAII members.

### Finding the node, scene and sibling components

`ownerNode() const` returns a borrowed pointer. `scene()` follows the owner to its Scene. A detached component has neither, and a node in a standalone subtree can have no Scene. Use the public accessors instead of assigning the protected `_owner` field.

```cpp
void update(float) override
{
    auto* node = ownerNode();
    if (!node)
    {
        return;
    }
    auto* transform = node->transform();
    auto* camera = node->getComponent<bg2e::scene::CameraComponent>();
    if (transform && camera)
    {
        // Both belong to this node. Read the pose in world coordinates.
        const auto pose = transform->worldMatrix();
        // Use pose to update a camera guide.
    }
}
```

Include `<bg2e/scene/Node.hpp>` and `<bg2e/scene/Scene.hpp>` when calling their methods. Include the concrete component header for a typed lookup.

| Accessor | Meaning |
|---|---|
| `node->transform()` | Local Transform. `matrix()` is relative to the parent, `worldMatrix()` includes ancestors. |
| `node->camera()`, `light()`, `environment()` | Common components on this node. Check for null before use. |
| `node->drawable()`, `drawableInstance()`, `drawableRender()` | Geometry owner, an instance, or their common rendering interface. Choose the interface if either representation works. |
| `node->getComponent<T>()` | Exact concrete type first, then a compatible subtype. Player controller lookup selects the first compatible controller in component order. |
| `node->parent()`, `scene()->rootNode()` | Move up the hierarchy or begin a graph traversal. Local component lookup does not search ancestors. |
| `scene()->isSimulating()`, `activePlayer()`, `mainCamera()` | Test playback, find the active controller, or resolve the scene viewpoint. An active player is optional. A usable camera is required for simulation. |

`Node::addComponent` accepts shared ownership, a unique pointer or an owning raw pointer. Prefer `std::make_shared<T>()` when you need a handle for later removal. Never give it a stack object. `Component` inherits `enable_shared_from_this<Component>`. Use `weak_from_this()` for a callback that can outlive an attached component. Avoid retaining the owner through a strong reference. A borrowed pointer can become invalid when the graph changes.

### Priority and persistence flags

`setPriority(uint32_t)` marks the owner's ordering dirty when the value changes. `priority()` defaults to zero. `orderedComponents()` uses descending priority and a stable sort for ties. `components()` exposes the unordered lookup table. A priority of 20 puts a component before one at 10 **within the same pass on that node**. It cannot make `update` run before `animate` or move work between nodes. Set priorities before starting simulation because the delegate records its participant order at startup.

`setIgnoreSerialization(true)` excludes the instance from node serialization. Query it with `ignoreSerialization()`. This is useful for temporary helpers. It neither disables updates nor defines how the object is cloned.

## Scene updates and simulation

### Ordinary visitor callbacks

[UpdateVisitor](../../../lib/src/bg2e/scene/UpdateVisitor.cpp) skips disabled branches by default. On **each visited node** it first calls `animate(float delta)` on all ordered components, then `update(float delta)` on all of them. For example, an animation component can evaluate a bone pose in `animate` and a second component can read that pose in `update`. This guarantees ordering on the same node only.

Both receive seconds supplied by the caller. A host can run a zero-duration pass when attaching a scene. Recompute derived state if necessary, but avoid dividing by zero. A standalone host can explicitly run a pass with `bg2e::scene::UpdateVisitor{}.update(root, seconds)` where `root` is a `Node*`. Avoid duplicating an existing renderer pass.

`resizeViewport(const bg2e::math::Viewport& viewport)` comes from `ResizeViewportVisitor`. Use it to update projection or layout parameters that depend on the target dimensions. A resize is independent of simulation and may occur before the first normal update.

### One simulation session

[SimulationDelegate](../../../lib/src/bg2e/physics/SimulationDelegate.cpp) builds an ordered list from the enabled graph, including ordinary components outside physics domains. It selects the initial player before invoking `simulationStarted()`. Use this point to reset timers, resolve runtime targets or acquire input. Composer runs behaviors on an [evaluated copy](../../../apps/bg2e_composer/src/EvaluatedSceneSnapshot.cpp). Look up targets in the current scene so gameplay changes affect that copy.

For each running `SimulationDelegate::update(seconds)` the order is

1. Call `simulationUpdate(float delta)` once on every participant with the full incoming duration in seconds.
2. Determine which domains are suspended and accumulate elapsed time for active clocks.
3. For each due tick, advance platforms and prepare bodies, then call `beforePhysicsStep(float delta)` for participants whose clock is due.
4. Consume character intent, prepare triggers, solve due worlds and collect overlap changes. Publish character and body poses to the nodes.
5. Call `afterPhysicsStep(float delta)` for those participants. Repeat steps 3–5 while ticks remain, up to eight per update.
6. Dispatch queued trigger events. In the [draw loop](../../../lib/src/bg2e/draw/RenderLoop.cpp), the attached simulation runs before the draw delegate's frame update. The renderer can still run the ordinary scene visitor.

At 60 Hz with an empty accumulator, a frame of 1/120 s gets one `simulationUpdate` and zero fixed steps. The next 1/120 s frame gets another `simulationUpdate` and one pair of fixed callbacks, each with 1/60 s. A 1/30 s frame normally gets two pairs. The fixed callbacks receive the clock's step duration even during catch-up. They are useful for repeatable control logic. In particular, character intent submitted in `beforePhysicsStep` is consumed in that tick, while body preparation has already happened.

Participants in a domain use that domain's [configured update frequency](PhysicsDomainComponent.md), and participants outside domains use the global 60 Hz fixed clock. A suspended domain skips its fixed callbacks while `simulationUpdate` continues. Stopping the session suppresses **all three**. Ordinary `animate` and `update` remain available whenever the host visits the graph. Use the guard in the workshop to keep a preview from advancing twice.

`simulationStopped() noexcept` runs in reverse startup order. Startup failure also unwinds components whose start was invoked, including the one that threw. Cleanup must tolerate partial initialization and must never throw. Clear held input and release session-specific handles here. Use deferred subtree operations for structural changes during playback.

### Spawning and retiring subtrees during playback

Build a detached subtree completely before calling `spawn(child)`. The caller prepares components, descendants, asset references and required resources. The operation retains the subtree and appends it as the last child of the receiving Node at the next available main-loop safe update. From a Component, the receiving node is its owner. All ordinary physics placement rules still apply. Rigid bodies may be spawned at any descendant level of their nearest domain. Use `physicsDomainNode()->spawn(child)` after checking the domain when direct placement is desired (or required for a character controller).

Both Node and Component accept an optional completion function taking a borrowed `Node*`. For example, an effect emitter can record the identifier of an effect once the scene has accepted it.

```cpp
spawn(effect, [](bg2e::scene::Node* attached)
{
    recordEffectStart(attached->identifier());
});
```

Here `effect` is a prepared shared node and `recordEffectStart` is an application function. During playback the callback follows physical registration and the enabled components' `simulationStarted()`. Ordinary updates begin on the next visit. Disabled branches follow the same participation rules as at session startup.

Call `despawn()` on the node to retire, or on one of its components. The request takes effect after the current traversal. `despawn(callback)` invokes the callback once the subtree has received its stop callbacks, left the physics worlds and lost its parent and scene. The engine holds the node alive throughout the callback. Use `node->shared_from_this()` there to retain it for reuse. Overlapping requests only notify the operation that actually removed its target. The scene root stays attached. A running scene still needs an enabled camera and each surviving physical character or body needs its required collider.

The `Node::spawn` and `Node::despawn` overloads above return `void`. Component operations return `false` silently when detached and `true` when delegated. Only the callback confirms completion. Stale scene or simulation requests are discarded. Keep captures valid until delivery, for example by capturing a weak pointer.

**Low-level hosts.** Drive component visitors, simulation and these requests on the main thread. Run an active `app::MainLoop` to drain deferred operations between frames. Both spawn and despawn use `safeUpdateScene`, including its batched GPU wait and exclusive-operation guard. Calling a visitor or stepping a standalone simulation by hand only advances that visitor or simulation. Applications using the engine loop should advance simulation exactly once per scene update.

### Spawning from the SDK library

In `<bg2e/scene/Node.hpp>`, call the following on the intended parent.

```cpp
bool spawnFromLibrary(const std::string& idPath,
    std::function<void(Node&)> prepare = {},
    std::function<void(Node*)> onSpawned = {});
```

Pass a bare catalog ID path such as `primitives/sphere` or `axis-demo`.
The SDK uses the [application snapshot](../app/MainLoop.md#application-mode-and-library-lifetime)
and the parent's active drawable cache. Standalone operation, a missing
loop, a detached parent, an unavailable cache or a failed lookup returns
`false` with a warning. A standalone call never attempts catalog access.

A successful request shares the deferred queue and scene generation checks
of `spawn`. At a safe update, a BG2 becomes a linked instance and a JSON
prefab expands into a new tree. The optional `prepare` function configures
that realized, detached tree before attachment. Capture input values by
value. Do not attach the candidate yourself. Preparation failures discard
the request. A changed scene, simulation, catalog snapshot or cache can
also invalidate pending work. Only `onSpawned` confirms attachment and
simulation registration. Its pointer is borrowed.

See the [click launcher](../../sdk_quickstart_part_3.md#6-fire-a-library-sphere-on-each-click)
for per-shot physics and expiration.

## Input and triggers

### Device events

[InputVisitor](../../../lib/src/bg2e/scene/InputVisitor.cpp) forwards events to components in node order. The host chooses which events and subtree to forward. A simulation delegate can route input, and an editor can also use an input visitor while playback is stopped. Guard gameplay-specific input when both paths exist.

| Callback | Use |
|---|---|
| `keyDown(const bg2e::app::KeyEvent&)`, `keyUp(const bg2e::app::KeyEvent&)` | Start and end a held action. Read `event.key()`. |
| `mouseMove(int x, int y)` | Absolute pointer position for hovering or dragging |
| `mouseButtonDown(int button, int x, int y)`, `mouseButtonUp(int button, int x, int y)` | Start or finish a drag at a position |
| `mouseWheel(int deltaX, int deltaY)` | Horizontal and vertical scroll increments, for example camera zoom |
| `relativeMouseMove(int dx, int dy)` | Relative motion for mouse look. These are displacements, so multiplying them by frame time again changes sensitivity. |
| `mouseCaptureLost() noexcept` | Cancel capture-dependent actions and discard pending motion |
| `focusLost()` | Clear held keys and buttons when release events might never arrive |

`setRelativeMouseMode(bool enabled)` requests capture or release and returns success. It routes through the simulation delegate when available and otherwise uses the application's input delegate. Request capture from the active controller and check the result. Losing capture need not stop simulation.

For continuous actions, record input as it arrives and integrate it on the appropriate clock. This excerpt measures held time independently of keyboard repeat rate.

```cpp
bool held = false;
float heldSeconds = 0.0f;

void keyDown(const bg2e::app::KeyEvent& event) override
{
    if (event.key() == bg2e::app::KeyEvent::KeySpace)
    {
        held = true;
    }
}
void keyUp(const bg2e::app::KeyEvent& event) override
{
    if (event.key() == bg2e::app::KeyEvent::KeySpace)
    {
        held = false;
    }
}
void focusLost() override
{
    held = false;
}

void simulationStarted() override
{
    held = false;
    heldSeconds = 0.0f;
}
void simulationUpdate(float delta) override
{
    if (held)
    {
        heldSeconds += delta;
    }
}
```

### Solid collisions

Override `onCollisionEnter(std::weak_ptr<Node> self, std::weak_ptr<Node> other, const CollisionInfo& info)` in a component on a rigid body or standalone static collider. Both owners receive one event when the pair starts touching, even if several child colliders make contact. Separation followed by contact generates another event. Sensors and virtual characters use separate contact handling. Trigger masks do not filter solid impacts.

`bg2e::scene::CollisionInfo` contains a representative contact midpoint (`point`) and a unit normal pointing toward the recipient (`normal`), both in scene world coordinates. `relativeSpeed` is the magnitude of the relative velocity at that point in metres per second, including rotation.

Callbacks run on the simulation caller after all fixed steps for the frame. Use `despawn()` to queue removal through the main loop. A projectile that should react only once can set a flag before requesting removal because several distinct impacts may already be queued.

### Trigger events

Derive from [TriggerBaseComponent](TriggerBaseComponent.md) to track an independent sensor. Implement `volume()` with a box, sphere, capsule or cylinder and `triggerMask()` with the accepted visitor layers. The nearest physics domain owns the sensor. Override `onSensorEnter(other)` and `onSensorExit(other)` to receive only that sensor's transitions after the fixed steps. Both take a weak node reference.

A specialized sensor keeps its transitions private by default. Override `broadcastsTriggerEvents()` to return `true` to also send the conventional events described below. [TriggerComponent](TriggerComponent.md) enables this broadcast. [UIInteractionComponent](UIInteractionComponent.md) uses private callbacks. A separate sensor on the same node can therefore track a different volume without firing a conventional light switch. The `trigger()` shortcuts still select the conventional component.

`onTriggerEnter` and `onTriggerExit` each receive two `std::weak_ptr<bg2e::scene::Node>` arguments. Both sides receive the event with their **own** node first. A component on the visitor can react just as a component on the sensor can. The peer may already have expired on exit. Several fixed ticks can produce an enter and an exit in the same frame, both delivered after the last tick.

```cpp
void onTriggerEnter(std::weak_ptr<bg2e::scene::Node>,
    std::weak_ptr<bg2e::scene::Node> other) override
{
    if (auto peer = other.lock())
    {
        // Copy the identifier while the node is alive.
        lastVisitor = peer->identifier();
    }
}
```

Here `lastVisitor` is a string member. For a single-occupant switch, release the switch on exit even if `other.lock()` fails. For multiple visitors track membership individually. See the [SDK light trigger](../../sdk_quickstart_part_1.md#5-write-a-light-trigger) for a complete application.

## Cloning, saving and loading

Separate **authored state** (speed, axis, asset reference) from **runtime state** (elapsed time, a resolved pointer, a device allocation). A useful test is to ask what a second instance should know if a user duplicates the node halfway through playback.

| Method | Base implementation | What an application component supplies |
|---|---|---|
| `typeName() const` | Pure virtual | Stable scene type ID, usually supplied by a macro |
| `clone() const` | Pure virtual | Independent, detached copy of the exact concrete type |
| `serialize(basePath)` | Creates a JSON object with `type` and `priority` | Extend it with all persistent settings for ordinary serialization |
| `serializeReferences(basePath)` | Throws `std::logic_error` | Return a graphics-free representation including asset references. Required for typed node saves. |
| `deserialize(data, basePath)` | Throws `std::logic_error` | Restore common fields and application data without loading resources. Required for typed loading. |
| `loadResources(engine, progress)` | Does nothing | Override when a parsed declaration needs files, CPU data or GPU objects to become usable |

### Copying for editing and simulation

`clone()` returns `std::shared_ptr<bg2e::scene::Component>`. Construct the concrete type, copy configuration, preserve priority and the serialization flag, and leave the owner null. A default copy of an attached object risks copying the owner pointer. Never return `shared_from_this()`. Duplicate mutable resources independently or rebuild them according to their resource contract. Recreate per-instance handles and resolve graph references against the destination graph.

[Component cloning](../../../lib/src/bg2e/scene/StructuralEditing.cpp) rejects a null result, the source itself, an owned result or a changed dynamic type. For example, inheriting a clone that constructs a base Camera would lose a custom camera's behavior. Composer can reach this path when entering simulation even if the user never chooses Duplicate.

### From a scene file to a live component

1. The loader reads the JSON `type` and asks the factory for a detached default instance. The registered ID and `typeName()` must agree. An unknown type can be skipped with a warning and subsequently disappear on a typed save.
2. `deserialize(std::shared_ptr<bg2e::json::JsonNode> data, const std::filesystem::path& basePath)` parses that instance. Call the protected `deserializeCommon(data)` to restore priority. Read fields through `bg2e::json::ObjectReader`, supply defaults for older scenes and validate values through the same setters used by the inspector. Use `basePath` for relative references. Do not rely on an owner, open files or access a device here.
3. When resources are requested, `loadResources(bg2e::draw::Engine& engine, bg2e::scene::SceneLoadProgress* progress)` realizes them synchronously. The progress pointer can be null. The host must arrange a safe point with frame and background producers stopped. A graphics-free read may never request this stage. Defer graph-dependent gameplay setup to session startup.
4. On save, [Node](../../../lib/src/bg2e/scene/Node.cpp) calls `serializeReferences` on included components. Both serializers return `std::shared_ptr<bg2e::json::JsonNode>` and take a `const std::filesystem::path&`. Start with `Component::serialize(basePath)`, add the settings and return the object. If ordinary serialization is already free of resource operations, `serializeReferences` can simply return `serialize(basePath)`. Calling the base `serializeReferences` throws.

For example, a sound emitter can store `"audio/bell.wav"` and a gain value. Parse the path and gain without reading the WAV, decode audio during resource loading, and start playback on a trigger. Save the path relative to the destination and the gain. Exclude the decoded buffer and playback cursor. An axis animation needs only numbers and a boolean, so it inherits the empty resource hook.

See [scene references](../db/SceneReferences.md) and [resource I/O](../db/DrawResourceIO.md) for asset-specific rules.

## Dependencies and the Composer inspector

A dependency says what must be present. A compatibility rule describes a conflict with something that is already present. Both queries are read-only and default to reporting nothing.

- `collectDependencyIssues(const ComponentValidationContext& context, std::vector<ComponentIssue>& issues) const` appends an issue for each unmet requirement. Inspect `context.node`, which can differ from the current owner. `context.scene` can be null. Respect `context.root` when searching a document subtree.
- `checkCompatibility(const Component& other) const` returns `std::optional<ComponentIssue>`. Return `std::nullopt` for a compatible pair. Each direction is checked separately. For example, Text can explain a conflict with another Drawable without the Drawable knowing anything about Text.

A component that owns an exclusive motion channel could implement this rule inside its class, assuming `OtherMotor` is a complete component type.

```cpp
std::optional<bg2e::scene::ComponentIssue> checkCompatibility(
    const bg2e::scene::Component& other) const override
{
    if (dynamic_cast<const OtherMotor*>(&other))
    {
        return bg2e::scene::ComponentIssue{
            "motor.multiple", bg2e::scene::ComponentIssueSeverity::Warning,
            "Two motors write this node's position.",
            "Move one motor to a child node.", {}};
    }
    return std::nullopt;
}
```

### What happens when a Camera has no Transform?

In [ComponentIssues.cpp](../../../lib/src/bg2e/scene/ComponentIssues.cpp), `CameraComponent::collectDependencyIssues` calls the internal `requireTransform(*this, context, issues)` helper. It searches the inspected node for a compatible Transform. If none exists, it appends the error `transform.missing`. To see the result, add a Camera to a node without a Transform and inspect that node.

1. Composer's component inspector calls `validateNodeComponents`. Each entry identifies the declaring component and, for a conflict, the related component.
2. The collapsed Camera header shows the issue count. Expand Camera to read **This component requires a transformation on this node.** The help text explains that Transform defines position, orientation and scale.
3. The built-in issue offers **Add Transform**. Its `ComponentIssueFix` constructs a fresh reversible command. The query itself leaves the node untouched. After the command adds Transform, the next inspection finds the dependency and clears the error.

Use `Error` for a missing essential dependency and `Warning` for an ambiguous or problematic configuration. Keep the issue code stable, state the consequence in the message and give a concrete remedy in `help`. The last field is a list of alternative fixes. An empty list still gives the user a useful diagnosis. Validation itself neither prevents attachment nor guarantees that runtime data is valid. Guard the actual operation as well. See [component issues and reversible fixes](ComponentIssues.md).

## Identity, registration and reflection

### Two names with different jobs

`BG2E_SCENE_COMP_CLASS_NAME(c)` expands to `typeid(*c).name()`. Pass a valid component pointer. Because Component is polymorphic, this names the concrete C++ type even through a base pointer. The free helper `bg2e::scene::componentName(component)` uses the same expression. Node uses this implementation-defined RTTI string as an in-process map key for insertion and removal. Plan for one entry per concrete class on a node. Different subclasses can occupy separate entries. Compiler and ABI changes can change the string.

`BG2E_COMPONENT_TYPE_NAME("workshop.AxisMotion")` goes **inside the public section of the class**. It defines both `staticTypeName()` for use before construction and the virtual `typeName() const` for an instance. This is the stable string used in a scene file, in the component factory and as the reflection type name. A display label such as “Axis Motion” can change without invalidating old scenes. Renaming a saved type ID requires a migration.

### What registration provides

The factory answers “how do I construct this type?” Reflection describes the properties a tool can read and write. The editable registration also tells Composer that it can create, remove and edit the component through its command system. None of these operations generates the JSON or clone implementation.

For a default-constructible `Motor` with a float getter and setter, a plugin can expose a setting in three lines.

```cpp
bg2e::reflection::TypeInfoBuilder<Motor> type(Motor::staticTypeName());
type.property("speed", &Motor::speed, &Motor::setSpeed).displayName("Speed");
registrar.registerEditableComponent<Motor>(type.build());
```

The getter supplies the current value and its type. The setter must accept a previous value again. Keep it focused on the setting so editing speed never starts a motor. A getter alone exposes an observation. Keep property keys stable independently of labels. A runtime-only plugin can use `registerComponent<T>` instead. Use the supplied registrar only during `registerComponents` so the host can track ownership and unload safely.

See [reflection](../reflection/index.md), [property builders](../reflection/Builder.md) and [editing application components](ComponentEditing.md) for nested objects, metadata and custom editing.

## Workshop: animate a node

Build **Axis Motion** for a visible, asymmetric object such as a sign. With the default settings it turns 90 degrees per second about Y and moves half a scene unit above and below its starting position once per second. It needs a Transform and no physics. Use a node whose pose is controlled by this component alone.

### Step 1. Create an application

For an existing standalone host, continue to step 2. For an SDK application, start at the engine checkout with CMake 3.23+, a C++20 toolchain, the native engine dependencies and `VULKAN_SDK` pointing to your Vulkan SDK. Use Xcode on macOS, Ninja on Linux or Visual Studio 2022 x64 on Windows. Choose a new or empty destination outside the checkout with an existing parent directory.

**macOS or Linux**

```bash
./scripts/create_application_project.sh \
  --destination "$HOME/Workshop" --name Workshop --id org.example.workshop
```

**Windows PowerShell**

```powershell
.\scripts\create_application_project.ps1 -Destination "$HOME\Workshop" -Name Workshop -Id org.example.workshop
```

| Bash / PowerShell | Meaning |
|---|---|
| `--destination` / `-Destination` | Required path including the new project directory |
| `--name` / `-Name` | Required Player executable name. Start with a letter and use ASCII letters, digits, underscores or hyphens, up to 64 characters. |
| `--id` / `-Id` | Required lowercase reverse-DNS product ID. Choose your own stable ID for distribution. |
| `--configuration` / `-Configuration` | Optional `Debug` or `Release`. Omitting it builds and installs both configurations. |
| `--vulkan-sdk` / `-VulkanSdk` | Optional SDK path overriding the environment for this invocation |

Create exports the engine and seeds the shared plugin, Composer, Player and starter content. The [SDK quickstart](../../sdk_quickstart_part_1.md) covers prerequisites, updating and adding platforms. Use an SDK containing `Component::simulationUpdate` and matching binaries for both hosts.

### Step 2. Define the class

Create `plugin/src/AxisMotion.hpp` in the generated project, or `AxisMotion.hpp` in your standalone source directory. Keep the project's license header above the code. **Append the C++ blocks from steps 2 through 6 in order to the same header.** The class and namespace remain open across several blocks. The implementation is inline so the example needs no separate source file.

```cpp
#pragma once

#include <bg2e/json/NodeReader.hpp>
#include <bg2e/math/glm.hpp>
#include <bg2e/reflection/Builder.hpp>
#include <bg2e/scene/Component.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

namespace workshop {

class AxisMotion final : public bg2e::scene::Component {
  public:
```

### Step 3. Name the type and define its settings

Use an explicit integer for each axis so the file format survives a reordering of the choices. Rotation is signed in degrees per second. Oscillation speed is frequency in cycles per second (Hz). Amplitude is the maximum distance from the center, half the total travel. The preview switch starts off.

```cpp
    BG2E_COMPONENT_TYPE_NAME("workshop.AxisMotion")

    enum class Axis { X = 0, Y = 1, Z = 2 };

    Axis axis() const
    {
        return _axis;
    }
    void setAxis(Axis value)
    {
        _axis = value == Axis::X || value == Axis::Z ? value : Axis::Y;
    }
    float angularSpeed() const
    {
        return _angularSpeed;
    }
    void setAngularSpeed(float value)
    {
        _angularSpeed = value;
    }
    float frequency() const
    {
        return _frequency;
    }
    void setFrequency(float value)
    {
        _frequency = std::max(0.0f, value);
    }
    float amplitude() const
    {
        return _amplitude;
    }
    void setAmplitude(float value)
    {
        _amplitude = std::max(0.0f, value);
    }
    bool preview() const
    {
        return _preview;
    }
    void setPreview(bool value)
    {
        _preview = value;
    }

    std::shared_ptr<Component> clone() const override
    {
        auto copy = std::make_shared<AxisMotion>();
        copy->_axis = _axis;
        copy->_angularSpeed = _angularSpeed;
        copy->_frequency = _frequency;
        copy->_amplitude = _amplitude;
        copy->_preview = _preview;
        copy->setPriority(priority());
        copy->setIgnoreSerialization(ignoreSerialization());
        return copy;
    }
```

### Step 4. Save and restore the settings

There are no external resources. Both save paths can return the same representation. The clone and JSON omit the current phase and cached matrix so each instance takes its own starting pose.

```cpp
    std::shared_ptr<bg2e::json::JsonNode> serialize(
        const std::filesystem::path& path) override
    {
        using bg2e::json::JSON;
        auto data = Component::serialize(path);
        auto& fields = data->objectValue();
        fields["axis"] = JSON(static_cast<int>(_axis));
        fields["angularSpeed"] = JSON(_angularSpeed);
        fields["frequency"] = JSON(_frequency);
        fields["amplitude"] = JSON(_amplitude);
        fields["preview"] = JSON(_preview);
        return data;
    }
    std::shared_ptr<bg2e::json::JsonNode> serializeReferences(
        const std::filesystem::path& path) override
    {
        return serialize(path);
    }
    void deserialize(std::shared_ptr<bg2e::json::JsonNode> data,
        const std::filesystem::path&) override
    {
        deserializeCommon(data);
        bg2e::json::ObjectReader reader(data);
        setAxis(static_cast<Axis>(reader.getInteger<int>("axis").value_or(1)));
        setAngularSpeed(reader.getNumber("angularSpeed").value_or(90.0f));
        setFrequency(reader.getNumber("frequency").value_or(1.0f));
        setAmplitude(reader.getNumber("amplitude").value_or(0.5f));
        setPreview(reader.getBool("preview").value_or(false));
    }
```

### Step 5. Check the dependency and implement motion

`context.node` is const. Iterate its ordered components and accept subclasses of Transform. The inspector explains how to repair the node manually. The animation also handles a missing or replaced Transform at runtime.

```cpp
    void collectDependencyIssues(
        const bg2e::scene::ComponentValidationContext& context,
        std::vector<bg2e::scene::ComponentIssue>& issues) const override
    {
        for (const auto& component : context.node.orderedComponents())
        {
            if (dynamic_cast<const bg2e::scene::TransformComponent*>(component.get()))
            {
                return;
            }
        }
        issues.push_back({"workshop.axisMotion.transformMissing",
            bg2e::scene::ComponentIssueSeverity::Error,
            "Axis Motion needs a local pose to animate.",
            "Add a Transform to this node.", {}});
    }
```

Let `simulationUpdate` own playback. In `update`, check the current scene before doing any preview work. This also handles a detached editor subtree. Restore the starting pose on the first ordinary update after Preview is unchecked. In a standalone scene, restore a preview before starting playback and restore the simulated pose on stop. Composer creates a separate copy with its own starting matrix.

```cpp
    void update(float delta) override
    {
        auto* current = scene();
        if (current && current->isSimulating())
        {
            return;
        }
        if (_preview)
        {
            advance(delta);
        }
        else
        {
            restore();
        }
    }

    void simulationStarted() override
    {
        restore();
    }
    void simulationUpdate(float delta) override
    {
        advance(delta);
    }
    void simulationStopped() noexcept override
    {
        restore();
    }

  protected:
    void willRemoveFromNode(bg2e::scene::Node*) override
    {
        restore();
    }

  private:
    Axis _axis = Axis::Y;
    float _angularSpeed = 90.0f;
    float _frequency = 1.0f;
    float _amplitude = 0.5f;
    bool _preview = false;

    std::weak_ptr<Component> _target;
    glm::mat4 _base{1.0f};
    float _angle = 0.0f;
    float _phase = 0.0f;

    void restore() noexcept
    {
        if (auto target = _target.lock())
        {
            if (ownerNode() && target->ownerNode() == ownerNode())
            {
                auto* transform = static_cast<bg2e::scene::TransformComponent*>(target.get());
                transform->setMatrix(_base);
            }
        }
        _target.reset();
    }
```

Use the selected axis in **parent coordinates**. Save the original local matrix once. Separate its translation from the linear part before rotating so the object spins around its own origin instead of orbiting the parent origin. Preserve the existing orientation and scale by multiplying the original linear part on the left by the new rotation.

Accumulate angle and phase separately. A full cycle is 2π radians. The displacement at any instant is `amplitude * sin(phase)`. Rebuilding from the starting matrix avoids adding an absolute displacement to the previous frame and drifting away. Wrapping both angles keeps them small during long sessions.

```cpp
    void advance(float delta)
    {
        auto* node = ownerNode();
        auto* transform = node ? node->transform() : nullptr;
        if (!transform)
        {
            _target.reset();
            return;
        }
        if (_target.lock().get() != transform)
        {
            _target = transform->weak_from_this();
            _base = transform->matrix();
            _angle = 0.0f;
            _phase = 0.0f;
        }

        constexpr float turn = 2.0f * std::numbers::pi_v<float>;
        _angle = std::fmod(_angle + glm::radians(_angularSpeed) * delta, turn);
        _phase = std::fmod(_phase + turn * _frequency * delta, turn);

        glm::vec3 direction(0.0f);
        direction[static_cast<int>(_axis)] = 1.0f;
        auto linear = _base;
        linear[3] = glm::vec4(0, 0, 0, 1);
        auto pose = glm::rotate(glm::mat4(1.0f), _angle, direction) * linear;
        const auto offset = direction * (_amplitude * std::sin(_phase));
        pose[3] = _base[3] + glm::vec4(offset, 0.0f);
        transform->setMatrix(pose);
    }
};
```

Setting angular speed to zero holds the current angle. Setting frequency to zero freezes the wave at its current phase. Set amplitude to zero to center the object immediately on the next update. Change axis during preview to see both motions switch together.

### Step 6. Describe the inspector

Finish `AxisMotion.hpp` with a function that builds metadata shared by both registration paths. The enum options give the inspector three named choices. The numeric labels carry units and the boolean supplies the **Preview** checkbox. The setters enforce nonnegative frequency and amplitude even when values come from a file.

```cpp
inline bg2e::reflection::TypeInfo axisMotionType()
{
    using T = AxisMotion;
    bg2e::reflection::TypeInfoBuilder<T> type(T::staticTypeName());
    type.displayName("Axis Motion");
    type.property("axis", &T::axis, &T::setAxis)
        .displayName("Axis")
        .enumValue("X", T::Axis::X)
        .enumValue("Y", T::Axis::Y)
        .enumValue("Z", T::Axis::Z);
    type.property("angularSpeed", &T::angularSpeed, &T::setAngularSpeed)
        .displayName("Angular speed (deg/s)");
    type.property("frequency", &T::frequency, &T::setFrequency)
        .displayName("Oscillation speed (Hz)").min(0.0);
    type.property("amplitude", &T::amplitude, &T::setAmplitude)
        .displayName("Amplitude (scene units)").min(0.0);
    type.property("preview", &T::preview, &T::setPreview)
        .displayName("Preview");
    return type.build();
}

} // namespace workshop
```

### Step 7. Register the component at startup

Choose **one** path per host. The helper `axisMotionType()` returns metadata by value so it survives the local builder. Both paths use the same type ID and default constructor.

#### A. Standalone executable with the component linked directly

Put the following at file scope in the source containing your application entry point. Register the factory once before any scene load or reflection lookup. The standalone host owns this registration for the lifetime of the process.

```cpp
#include "AxisMotion.hpp"
#include <bg2e/reflection/Registry.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <stdexcept>

namespace workshop {

void registerAxisMotion()
{
    using Factory = bg2e::scene::ComponentFactoryRegistry;
    auto result = Factory::get().registerComponent(AxisMotion::staticTypeName(), []
    {
        return new AxisMotion();
    });
    if (result != Factory::RegistrationResult::Registered)
    {
        throw std::runtime_error("Cannot register workshop.AxisMotion");
    }
    bg2e::reflection::TypeRegistry::get().registerType(axisMotionType());
}

}
```

For an application written from scratch, call it in `main` before the application startup code can read a scene. Here `runApplication` represents your own host function.

```cpp
int main(int argc, char** argv)
{
    workshop::registerAxisMotion();
    return runApplication(argc, argv);
}
```

A host constructing its graph by hand can use `node->addComponent(std::make_shared<workshop::AxisMotion>())`. To play, start a `bg2e::physics::SimulationDelegate` with a shared Scene containing a usable camera. Attach it to the host's simulation loop or call `simulation.update(seconds)` once per scene update yourself. Use only one driver. Call `simulation.stop()` on exit. The ordinary visitor alone drives only the preview. Direct registration in this executable has no effect on a separately launched Composer.

#### B. Common plugin for a generated SDK project

In `plugin/src/ApplicationPlugin.cpp`, keep the generated includes and add these includes and the registration function above the plugin class, at global scope.

```cpp
#include "AxisMotion.hpp"
#include <bg2e/plugin/ComponentRegistrar.hpp>

namespace workshop {

void registerAxisMotion(bg2e::plugin::ComponentRegistrar& registrar)
{
    if (registrar.registerEditableComponent<AxisMotion>(axisMotionType()) ==
        bg2e::plugin::ComponentRegistrar::Result::Registered)
    {
        registrar.declareNoFileDependencies(AxisMotion::staticTypeName());
    }
}

}
```

Call it inside the generated `ApplicationPlugin::registerComponents`. Keep any existing registrations, the generated `info()` and `BG2E_DEFINE_PLUGIN(ApplicationPlugin)`.

```cpp
void registerComponents(bg2e::plugin::ComponentRegistrar& registrar,
    const bg2e::plugin::PluginLoadContext&) override
{
    application::registerAxisRotate(registrar);
    workshop::registerAxisMotion(registrar);
}
```

Composer and Player each load the common plugin at startup. The supplied registrar installs the factory, metadata and editing support together. Do not retain it or call the standalone registration function from this plugin.

### Step 8. Try the component

Close both hosts. From the generated project root configure and build with the matching preset. On macOS use `macos-debug`, on Linux `linux-debug` and in Windows PowerShell `windows-debug`. The host targets build and deploy the common plugin.

```bash
preset=macos-debug  # Use linux-debug on Linux
cmake --preset "$preset" -DVULKAN_SDK="$VULKAN_SDK"
cmake --build --preset "$preset" --target bg2e_composer
cmake --build --preset "$preset" --target bg2e_player
```

```powershell
$preset = 'windows-debug'
cmake --preset $preset "-DVULKAN_SDK=$env:VULKAN_SDK"
cmake --build --preset $preset --target bg2e_composer
cmake --build --preset $preset --target bg2e_player
```

Use a separate node for each animation so the two components never drive the same Transform.

1. Launch Composer with the starter scene. Add **Axis Motion** to an empty node without a Transform. Expand the component to see the dependency error. Add **Transform** manually and verify that the message clears.
2. Place visible geometry under the node, or use a visible object with its own Transform. Move the animated node away from the origin. Check **Preview**. The object should spin in place and bob along Y. Composer [enables continuous rendering](../../../apps/bg2e_composer/src/AppDelegate.cpp). In a standalone host using DefaultRenderLoopDelegate, call `setContinuousRendering(true)` to keep preview updates running.
3. With the defaults, after 0.25 seconds the offset is +0.5 and the rotation is 22.5 degrees. At 0.75 seconds the offset is −0.5. After one second the object is centered and has turned 90 degrees. Try X and Z, then a negative angular speed.
4. Uncheck **Preview** and let the next update restore the starting pose before saving, editing the Transform or starting simulation. Preview writes directly to the live matrix. Composer takes its simulation copy from the pose visible at startup.
5. Start simulation with **Preview** off. Motion should still run. Stop and verify that the edited scene remains at rest. With Preview enabled during playback, the simulation guard prevents a second advance in the ordinary update.
6. Duplicate the node, change the copy's settings and verify that the original keeps its values. Save and reopen the scene, then run that startup scene in Player. If the type is missing, check plugin deployment and the registration report in each host. If the settings reset, compare the JSON keys written and read in step 4.
