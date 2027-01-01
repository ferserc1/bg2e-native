# CPU physics

Include [`<bg2e/physics/all.hpp>`](../../../lib/include/bg2e/physics/all.hpp) or `<bg2e/all.hpp>`. Link the engine. A headless caller can run the solver without creating a graphics device, window or scene.

| Task | Reference |
| --- | --- |
| Create a world and advance a fixed clock | [Runtime and World](World.md) |
| Share collision geometry or assemble a compound | [Shape and Geometry](Shape.md) |
| Choose mass, friction and motion, then query a body | [Bodies and handles](Bodies.md) |
| Walk, jump and teleport using motion intent | [Virtual characters](Characters.md) |
| Bind authored properties to a scene | [Scene components](../scene/index.md#physics-components) |

## Drop a sphere

The floor spans Y = −1 to 0. After two seconds the sphere's center should be near Y = 0.5 m. The returned state is a value and survives destruction of the world.

```cpp
#include <bg2e/physics/all.hpp>

bg2e::physics::BodyState dropSphere()
{
    using namespace bg2e::physics;
    Runtime runtime;
    World world(runtime);
    BodySettings floor;
    floor.shape = runtime.createShape(Box{{10, 1, 10}});
    floor.pose.position.y = -0.5;
    world.createBody(floor);

    BodySettings ball;
    ball.shape = runtime.createShape(Sphere{0.5f});
    ball.motion = Motion::Dynamic;
    ball.mass = Mass{1};
    ball.pose.position.y = 3;
    const auto handle = world.createBody(ball);
    for (int tick = 0; tick < 120; ++tick)
    {
        world.step();
    }
    return world.state(handle);
}
```

## Scene simulation

Use `#include <bg2e/physics/SimulationDelegate.hpp>` for scene-driven playback. Given a loaded `std::shared_ptr<bg2e::scene::Scene>` named `scene`, register the delegate during application initialization.

```cpp
auto simulation = std::make_shared<bg2e::physics::SimulationDelegate>();
simulation->start(scene);
setSimulationDelegate(simulation);
```

The render loop advances the registered delegate before scene updates. The delegate also forwards input through the graph when the application has no custom input delegate. Forward viewport input and focus loss from a custom delegate to the simulation delegate exactly once. It invokes the scene input visitor. For manual stepping, call `simulation->update(seconds)` outside the registered render loop. Call `stop()` before replacing the scene root.

Use [`Scene::setMainPlayer()`](../scene/Scene.md#camera-and-player-selection) for document selection and `Scene::setActivePlayer()` during playback. A null active player selects the configured camera. A player without a usable camera also uses that view. A character accepts domain-local XZ velocities through `setDesiredVelocity()`, a single jump request through `jump()` and cancellation through `stop()`.

See the [CPU regression probe](../../../tests/physics/world.cpp), [architecture](../../architecture/physics.md) and [Composer walkthrough](../../apps/composer/simulation.md).

For a windowed application that loads resources after graphics initialization,
register the idle delegate in `Application::init` and call `start` after
resource loading as in [bg2e_player](../../tutorials/bg2e_player/README.md).
The registered delegate receives one update per refreshed scene frame and
`RenderLoop` stops it before render delegate cleanup. Leave local shortcuts
unbound for uninterrupted playback.

## Sensors and interaction

The delegate discovers every [TriggerBaseComponent](../scene/TriggerBaseComponent.md)
in the scene. Each tracks its own visitor pairs. A [TriggerComponent](../scene/TriggerComponent.md)
also broadcasts transitions to both nodes. The delegate delivers queued
transitions after the fixed steps. Keep sensor state changes in the callbacks
so that inspector edits never activate a station.

While a [UIInteractionComponent](../scene/UIInteractionComponent.md) owns
input, the delegate routes keys and relative look motion to the station and
suppresses ordinary player input. `captureCursor()` declines requests during
interaction. Escape initiates the return and consumes the matching key-up.
Once control returns, a fresh Escape press can invoke the stop shortcut.

## Simulation shortcuts and cursor control

A standalone delegate starts without keyboard shortcuts. To opt in, configure local bindings before playback.

```cpp
using Key = bg2e::app::KeyEvent;
simulation->setShortcuts({
    .stop = {.key = Key::KeyEscape},
    .releaseCursor = {.altModifier = true, .key = Key::KeyEscape}
});
```

Outside an active interaction station the graph receives the original input. During relative input, a modified shortcut with a competing plain-key action runs on key-down. The matching key-up does not fire either action again. Use `setShortcuts({})` to clear them. Composer registers these chords through its workspace actions once. Its stop action queues a workspace transition so preview cleanup happens at the frame boundary.

Call `captureCursor()` or `releaseCursor()` on the running delegate. Both return a success flag. A component can call `setRelativeMouseMode(false)` when opening a menu and request capture again with `setRelativeMouseMode(true)`. During playback these requests use the same delegate. Override `mouseCaptureLost() noexcept` to clear held input without treating the window as unfocused.

To temporarily show a menu, call `releaseIfNeeded()`. It remembers an existing capture. Repeated calls leave that decision intact. `mouseInputCaptured()` reports the current state and `captureSuspended()` reports a pending restoration. Call `restoreCapture()` on a viewport click or when the menu closes. It succeeds without taking capture if there is nothing to restore. Any subsequent explicit capture or release takes precedence, including an explicit release when the cursor is already free. The application decides which clicks should restore capture.

### Component lifecycle

Use `Component::simulationUpdate(float delta)` for animation during playback. Each running `SimulationDelegate::update(seconds)` calls it once per participant before any fixed steps, with the full elapsed seconds. It runs even without physics domains or when a domain is suspended. Only participants whose clock advances receive `beforePhysicsStep` and `afterPhysicsStep` for each fixed step. All three callbacks cease when the session stops.

Override `Component::simulationStarted()` and `Component::simulationStopped() noexcept` for per-session initialization and cleanup. The delegate selects the initial player before invoking start callbacks on enabled participants in traversal order. The active FPS requests capture at this point. The delegate does not impose a new capture policy after startup. Stop invokes callbacks in reverse order, including the participant that threw during a failed start. A cleanup callback must handle partial initialization. The delegate releases any remaining capture on exit.
