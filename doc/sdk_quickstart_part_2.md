# Application SDK quickstart, part 2 — Launch and remove a ball

Continue in **Workshop**, the project from the [Application SDK quickstart](sdk_quickstart_part_1.md). Keep its lamp, floor, player, camera and single Physics Domain. In this part you will add two plugin components to the same scene. Walk into **Launch zone** and a ball appears at **Launch target**, rises with a slight sideways drift and falls onto the floor. Walk into **Removal zone** and that ball disappears after the delay set in Composer (five seconds by default). Leave and re-enter Launch zone to repeat the experiment.

## 1. Decide what belongs to the scene and what belongs to playback

| Scene object | Authored in Composer | Role during playback |
|---|---|---|
| Launch zone | Group with **Trigger** and the new **Ball Launcher** | Detect the player and request the launch |
| Launch target | Group with a Transform | Its origin sets the center of the ball at release |
| Ball visual | Ordinary Composer sphere, a direct child of Launch target | Supplies ready-to-use sphere geometry and material |
| Removal zone | Group with **Trigger** and the new **Ball Removal** | Capture the current ball on entry and start its timer |
| Workshop ball | Created by the plugin | A visible sphere with a Transform, sphere Collider and dynamic Rigid Body |

A **Physics Domain** establishes the coordinate system and physics world for its objects. In Workshop, gravity points down the domain's Y axis. The ball brings together four jobs on one node. Its Transform holds its pose, its drawable makes it visible, its Collider describes a sphere the physics world can touch, and its dynamic Rigid Body tells the solver to move it under gravity and respond to the floor. The two zones instead use Trigger volumes to report who crossed their boundaries.

The built-in Trigger reports overlaps to the other components on its node. In part 1, the callback identified the player by looking for a **First Person Controller** on the overlapping node. This example uses trigger layers as an alternative. Both zones detect only layer **1**, which Workshop reserves for the player. The physics system delivers an overlap event when the zone and the entering body share at least one layer. The ball can cross either zone without activating it, and neither callback needs to inspect the entering node.

There is one ball per launcher per session. Prepare its visual once during session startup. Keep the fully constructed ball detached until the player enters Launch zone. This lets the trigger callback work with a ready subtree, as required by `spawn`. The launcher keeps a strong reference so it can launch the ball again. The removal zone only needs a weak reference for its countdown.

### Optional shared ball visual

When you reach section 6, you can use the template’s **Unit primitives →
Sphere** in place of the sphere created in step 3. In the Scene workspace,
select the entry in **Window → Library Panel** and choose **Insert Model**.
Place it directly under **Launch target** and follow the same naming,
translation and scale instructions. Use only one child named `Ball visual`.
The supplied sphere has radius 0.5. Leave Axis Rotate off this node. The launcher uses
`drawableRender()`, so it can also clone this instance. Its material belongs
to the placement. Keep the registered BG2 and its textures in the library.
The component's target UUID still identifies a node in that scene. See the
[external SDK example](api/db/Library.md#external-sdk-example) for runtime
model loading, a prefab and a material patch.

## 2. Add the component definitions to the common plugin

Create `plugin/src/BallZones.hpp` and `plugin/src/BallZones.cpp` beside the Light Trigger files in Workshop. Start both files with the project license header as in part 1. Put the following declarations in the header. The two components share a registration function called by the plugin entry point.

A node in the graph is held through shared ownership. A `std::shared_ptr<Node>` keeps it alive, while a `std::weak_ptr<Node>` lets a component observe it without extending its lifetime. Calling `lock()` obtains a temporary shared pointer if the node still exists. This matters for events and timers because the scene can change between detecting an overlap and using its result.

The header exposes the authored settings, lifecycle methods and registration function. The source file contains the event handling and the ball’s physics setup.

```cpp
#pragma once

#include <bg2e/plugin/ComponentRegistrar.hpp>
#include <bg2e/scene/Component.hpp>
#include <bg2e/scene/DrawableRenderComponent.hpp>
#include <filesystem>
#include <memory>
#include <string>

namespace workshop {

using bg2e::scene::Node;
using BallJson = std::shared_ptr<bg2e::json::JsonNode>;

class BallLauncher final : public bg2e::scene::Component {
  public:
    BG2E_COMPONENT_TYPE_NAME("workshop.BallLauncher")

    std::string target() const;
    void setTarget(std::string value);
    float initialSpeed() const;
    void setInitialSpeed(float value);

    std::shared_ptr<Node> activeBall();

    std::shared_ptr<Component> clone() const override;
    BallJson serialize(const std::filesystem::path& path) override;
    BallJson serializeReferences(const std::filesystem::path& path) override;
    void deserialize(BallJson data, const std::filesystem::path&) override;

    void simulationStarted() override;
    void simulationStopped() noexcept override;

    void onTriggerEnter(std::weak_ptr<Node>, std::weak_ptr<Node>) override;

  private:
    static bool fitBallCollider(const bg2e::scene::DrawableRenderComponent& visual,
        bg2e::scene::ColliderComponent& collider);

    std::string _target;
    float _initialSpeed = 5.0f;
    std::shared_ptr<Node> _ball;
};

class BallRemoval final : public bg2e::scene::Component {
  public:
    BG2E_COMPONENT_TYPE_NAME("workshop.BallRemoval")

    std::string launcher() const;
    void setLauncher(std::string value);
    float despawnDelay() const;
    void setDespawnDelay(float seconds);

    std::shared_ptr<Component> clone() const override;
    BallJson serialize(const std::filesystem::path& path) override;
    BallJson serializeReferences(const std::filesystem::path& path) override;
    void deserialize(BallJson data, const std::filesystem::path&) override;

    void onTriggerEnter(std::weak_ptr<Node>, std::weak_ptr<Node>) override;
    void simulationUpdate(float delta) override;
    void simulationStopped() noexcept override;

  private:
    std::string _launcher;
    float _despawnDelay = 5.0f;
    std::weak_ptr<Node> _targetBall;
    float _remaining = 0.0f;
};

void registerBallZones(bg2e::plugin::ComponentRegistrar& registrar);

} // namespace workshop
```

## 3. Implement Ball Launcher

Start `plugin/src/BallZones.cpp` with the following includes. Leave `namespace workshop` open and append the remaining implementation listings in order.

```cpp
#include <BallZones.hpp>
#include <bg2e/base/Log.hpp>
#include <bg2e/scene/BoundingBox.hpp>
#include <algorithm>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/plugin/ComponentRegistrar.hpp>
#include <bg2e/reflection/Builder.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/Scene.hpp>

#include <cmath>
#include <random>
#include <filesystem>
#include <exception>
#include <memory>
#include <string>
#include <utility>

namespace workshop {
```

**Ball Launcher** has two authored properties. `target` is the UUID copied from Launch target. `initialSpeed` is the launch speed in metres per second, initially 5. Zero lets you drop the ball. The setter accepts finite, nonnegative values so scene loading and inspector editing follow the same rule.

**Preparing the ball.** In `simulationStarted()`, resolve the UUID in the component's own scene. This matters because Composer simulates an evaluated copy of the authored graph. Look up the enabled child named `Ball visual` and clone its rendering component. The common `drawableRender()` accessor works for an ordinary drawable owner in Player and a drawable instance in Composer's simulation copy. Copying just that component leaves the visual source's placement behind. The new ball gets its own Transform and its own physics components. Once the copied drawable is attached to the new ball, measure it with `scene::BoundingBox`. This utility includes visible submesh transforms and the node's world transform. At this point the ball has an identity Transform, no parent and no children, so the box describes exactly its visual in ball-local coordinates. The parked source node's placement has no effect on the measurement.

For a spherical visual, the width of the box is its diameter. Use the largest half-extent as the radius and the box center as the collider's local offset. A sphere one metre across gets a radius of 0.5 m, even if its mesh origin is away from its center. For other shapes this gives a spherical approximation. If the visual has no usable bounds, log the problem and leave the launcher idle.

A missing target or unusable visual is an authoring error. The launcher reports the affected setting through `bg2e_log_error` and returns with an empty `_ball`. Future entries then do nothing for this launcher. Other components continue running. Fix the setting in Composer and start playback again to repeat preparation.

At session startup, `activePlayer()` returns the active Player Controller. Read the trigger mask from the Character Controller on its node. If either controller is missing, log the setup error and leave the launcher idle. A new Rigid Body has all 32 trigger layers enabled. The expression `dynamics.triggerMask &= ~playerMask` clears every layer the player uses. With only layer **1** selected in Composer (`0x00000001`), the ball’s mask becomes `0xFFFFFFFE`. This setting filters trigger events only. The ball still collides with the floor.

**Reading the launch position.** A Transform's translation is measured from its parent. The marker might later be moved under a group in Composer. Reading its local translation would then give an offset from that group. `marker->physicsDomain()` searches up to the nearest domain, and `domain->relativePosition(marker)` expresses the marker's origin in that domain's coordinates. The new ball becomes a direct child of the domain, so that position is exactly what its own Transform needs.

**Launching the ball.** On player entry, resolve the target again to read its current position. Its nearest physics domain defines the coordinate system for the dynamic body. This example uses the domain as the new body’s immediate parent, although bodies can also be placed below intermediate grouping nodes. Set the Transform's translation with `relativePosition(target)`. For each launch, start with domain +Y and add independent random offsets between −0.1 and +0.1 to X and Y. X gives the ball a small sideways drift. Y varies the angle of that drift, and Z stays zero. Normalize the resulting direction before multiplying by `initialSpeed` so the inspector setting still gives the speed in metres per second. With the starter domain's downward gravity, the body rises, slows, then falls.

**Choosing when the graph changes.** A trigger callback runs while the engine is delivering simulation events. The graph and the physics world must agree about which nodes are active before the next update. `spawn()` queues the prepared node for a main-loop boundary, where the engine synchronizes graphics work, attaches the subtree and registers it with the running simulation. Resource preparation belongs before the request. The completion callback is the first point at which the launcher can report that attachment succeeded.

**Keeping track of the launch.** `spawn` queues attachment for the next safe scene update. Its callback runs after the enabled subtree has entered the simulation and its body has been registered. The launcher always submits the same prepared node. Once it is attached, subsequent entries leave it in place. Even if two requests reach the queue before the first attachment, the engine rechecks the parent at the safe boundary and attaches the node only once. The ball's parent and scene tell the removal zone whether it can start a countdown.

```cpp
std::string BallLauncher::target() const
{
    return _target;
}

void BallLauncher::setTarget(std::string value)
{
    _target = std::move(value);
}

float BallLauncher::initialSpeed() const
{
    return _initialSpeed;
}

void BallLauncher::setInitialSpeed(float value)
{
    if (std::isfinite(value) && value >= 0.0f)
    {
        _initialSpeed = value;
    }
}

std::shared_ptr<Node> BallLauncher::activeBall()
{
    if (_ball && _ball->parent() && _ball->scene() == scene())
    {
        return _ball;
    }
    return {};
}

std::shared_ptr<bg2e::scene::Component> BallLauncher::clone() const
{
    auto copy = std::make_shared<BallLauncher>();
    copy->setTarget(_target);
    copy->setInitialSpeed(_initialSpeed);
    copy->setPriority(priority());
    copy->setIgnoreSerialization(ignoreSerialization());
    return copy;
}

BallJson BallLauncher::serialize(const std::filesystem::path& path)
{
    auto data = Component::serialize(path);
    data->objectValue()["target"] = bg2e::json::JSON(_target);
    data->objectValue()["initialSpeed"] = bg2e::json::JSON(_initialSpeed);
    return data;
}

BallJson BallLauncher::serializeReferences(const std::filesystem::path& path)
{
    return serialize(path);
}

void BallLauncher::deserialize(BallJson data, const std::filesystem::path&)
{
    deserializeCommon(data);
    bg2e::json::ObjectReader reader(data);
    setTarget(reader.getString("target").value_or(""));
    setInitialSpeed(reader.getNumber("initialSpeed").value_or(5.0f));
}

bool BallLauncher::fitBallCollider(const bg2e::scene::DrawableRenderComponent& visual,
    bg2e::scene::ColliderComponent& collider)
{
    const bg2e::scene::BoundingBox bounds(visual.ownerNode());
    if (!bounds.isValid())
    {
        return false;
    }

    const auto half = bounds.halfSize();
    const auto center = bounds.center();
    const float radius = std::max({half.x, half.y, half.z});
    if (!std::isfinite(radius) || radius <= 0.0f ||
        !std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z))
    {
        return false;
    }

    auto geometry = collider.settings();
    geometry.kind = bg2e::scene::ColliderComponent::Kind::Sphere;
    geometry.radius = radius;
    geometry.offset = center;
    collider.setSettings(geometry);
    return true;
}

void BallLauncher::simulationStarted()
{
    _ball.reset();
    auto* current = scene();
    auto* marker = current ? current->findTarget(_target) : nullptr;
    if (!marker || !marker->physicsDomain())
    {
        bg2e_log_error << "Ball Launcher: set Launch target ID to a node inside the Physics Domain. ID: "
                       << _target << bg2e_log_end;
        return;
    }

    std::shared_ptr<Component> visual;
    for (const auto& child : marker->children())
    {
        if (child->name() == "Ball visual" && child->enabled())
        {
            if (auto* drawable = child->drawableRender(); drawable && drawable->resourcesLoaded())
            {
                try
                {
                    visual = drawable->clone();
                }
                catch (const std::exception& error)
                {
                    bg2e_log_error << "Ball Launcher: cannot copy Ball visual on "
                                   << marker->name() << ": " << error.what() << bg2e_log_end;
                    return;
                }
            }
            break;
        }
    }
    auto rendered = std::dynamic_pointer_cast<bg2e::scene::DrawableRenderComponent>(visual);
    if (!rendered || !rendered->resourcesLoaded())
    {
        bg2e_log_error << "Ball Launcher: add an enabled sphere named Ball visual under "
                       << marker->name() << " and check its drawable is loaded." << bg2e_log_end;
        return;
    }

    auto ball = std::make_shared<Node>("Workshop ball");
    ball->addComponent(new bg2e::scene::TransformComponent());
    ball->addComponent(std::move(visual));

    auto shape = std::make_shared<bg2e::scene::ColliderComponent>();
    if (!fitBallCollider(*rendered, *shape))
    {
        bg2e_log_error << "Ball Launcher: Ball visual under " << marker->name()
                       << " needs visible geometry with finite, nonzero bounds." << bg2e_log_end;
        return;
    }
    ball->addComponent(shape);

    auto* player = current->activePlayer();
    auto* character = player
        ? player->ownerNode()->getComponent<bg2e::scene::CharacterControllerComponent>()
        : nullptr;
    if (!character)
    {
        bg2e_log_error << "Ball Launcher: an active player with a Character Controller is required."
                       << bg2e_log_end;
        return;
    }

    const auto playerMask = character->settings().triggerMask;
    auto body = std::make_shared<bg2e::scene::RigidBodyComponent>();
    auto dynamics = body->settings();
    dynamics.mode = bg2e::scene::RigidBodyComponent::Mode::Dynamic;
    dynamics.triggerMask &= ~playerMask;
    body->setSettings(dynamics);
    ball->addComponent(body);
    _ball = std::move(ball);
}

void BallLauncher::simulationStopped() noexcept
{
    _ball.reset();
}

void BallLauncher::onTriggerEnter(std::weak_ptr<Node>, std::weak_ptr<Node>)
{
    if (!_ball || _ball->parent())
    {
        return;
    }
    auto* current = scene();
    auto* marker = current ? current->findTarget(_target) : nullptr;
    auto* domain = marker ? marker->physicsDomain() : nullptr;
    if (!domain)
    {
        bg2e_log_error << "Ball Launcher: launch target is missing or outside its domain. ID: "
                       << _target << bg2e_log_end;
        return;
    }

    _ball->transform()->setTranslation(domain->relativePosition(marker));
    auto* body = _ball->rigidBody();
    auto settings = body->settings();
    static thread_local std::mt19937 generator{std::random_device{}()};
    std::uniform_real_distribution<float> offset(-0.1f, 0.1f);
    const glm::vec3 direction{offset(generator), 1.0f + offset(generator), 0.0f};
    settings.linearVelocity = glm::normalize(direction) * _initialSpeed;
    body->setSettings(settings);

    domain->ownerNode()->spawn(_ball, [](Node* attached)
    {
        bg2e_log_info << "Spawned " << attached->name() << bg2e_log_end;
    });
}
```

The stable type name and both property keys are saved in the scene. The prepared ball belongs to one playback session. A clone copies the authored settings, priority and serialization flag. It starts with empty playback state. Both serializers can use the same representation because the only external reference is the target's UUID. Workshop's existing scene loader prepares the sphere's drawable before session startup.

## 4. Implement Ball Removal

Continue in `BallZones.cpp`. Give the second component two editable properties. `launcher` holds the UUID of **Launch zone**. `despawnDelay` is the number of simulation seconds to wait after the player enters. Its default is 5. When the player enters, find that node and ask its Ball Launcher for the currently attached ball. An empty zone entered before launch does nothing. Once armed, the timer belongs to that particular ball. Leaving the zone lets the countdown continue and repeated entry does not restart it.

Use `simulationUpdate(delta)` for the clock. It receives elapsed simulation-frame seconds once per running update, even on a frame with no fixed physics tick. When the elapsed total reaches the configured delay, queue `ball->despawn(...)`. Calling the method on the ball selects the correct subtree. Calling it on the removal component would retire Removal zone itself.

```cpp
std::string BallRemoval::launcher() const
{
    return _launcher;
}

void BallRemoval::setLauncher(std::string value)
{
    _launcher = std::move(value);
}

float BallRemoval::despawnDelay() const
{
    return _despawnDelay;
}

void BallRemoval::setDespawnDelay(float seconds)
{
    if (std::isfinite(seconds) && seconds >= 0.0f)
    {
        _despawnDelay = seconds;
    }
}

std::shared_ptr<bg2e::scene::Component> BallRemoval::clone() const
{
    auto copy = std::make_shared<BallRemoval>();
    copy->setLauncher(_launcher);
    copy->setDespawnDelay(_despawnDelay);
    copy->setPriority(priority());
    copy->setIgnoreSerialization(ignoreSerialization());
    return copy;
}

BallJson BallRemoval::serialize(const std::filesystem::path& path)
{
    auto data = Component::serialize(path);
    data->objectValue()["launcher"] = bg2e::json::JSON(_launcher);
    data->objectValue()["despawnDelay"] = bg2e::json::JSON(_despawnDelay);
    return data;
}

BallJson BallRemoval::serializeReferences(const std::filesystem::path& path)
{
    return serialize(path);
}

void BallRemoval::deserialize(BallJson data, const std::filesystem::path&)
{
    deserializeCommon(data);
    bg2e::json::ObjectReader reader(data);
    setLauncher(reader.getString("launcher").value_or(""));
    setDespawnDelay(reader.getNumber("despawnDelay").value_or(5.0f));
}

void BallRemoval::onTriggerEnter(std::weak_ptr<Node>, std::weak_ptr<Node>)
{
    if (!_targetBall.expired())
    {
        return;
    }
    auto* current = scene();
    auto* node = current ? current->findTarget(_launcher) : nullptr;
    auto* source = node ? node->getComponent<BallLauncher>() : nullptr;
    if (!source)
    {
        bg2e_log_error << "Ball Removal: set Launcher node ID to a node with Ball Launcher. ID: "
                       << _launcher << bg2e_log_end;
        return;
    }
    if (auto ball = source->activeBall())
    {
        _targetBall = ball;
        _remaining = _despawnDelay;
    }
}

void BallRemoval::simulationUpdate(float delta)
{
    auto ball = _targetBall.lock();
    if (!ball)
    {
        return;
    }
    if (ball->scene() != scene())
    {
        _targetBall.reset();
        return;
    }
    _remaining -= delta;
    if (_remaining <= 0.0f)
    {
        _targetBall.reset();
        ball->despawn([](Node* removed)
        {
            bg2e_log_info << "Removed " << removed->name() << bg2e_log_end;
        });
    }
}

void BallRemoval::simulationStopped() noexcept
{
    _targetBall.reset();
    _remaining = 0.0f;
}
```

With the default delay, if the player enters at simulation time 2 s and leaves at 3 s, the ball is due for removal at about 7 s. Entry copies the current delay into the timer once. With a delay of zero, the next simulation update queues removal. Each frame subtracts its elapsed seconds, so the five-second delay also works at a different frame rate. A fixed physics step would be appropriate for logic that must run alongside each solve. A gameplay countdown only needs elapsed simulation time.

The timer expires during a simulation update. Actual removal happens at the next safe boundary. At the log line the node has already left the scene and its physical body has left the world. The callback can still read its name. The launcher retains the detached node and will set its position and initial velocity anew on the next launch.

## 5. Register both components alongside Light Trigger

Finish `BallZones.cpp` with the following helper. Reflection gives Composer a field for each UUID and a numeric editor for launch speed. The speed label includes the unit. The stable property keys match the JSON keys used above.

```cpp
void registerBallZones(bg2e::plugin::ComponentRegistrar& registrar)
{
    bg2e::reflection::TypeInfoBuilder<BallLauncher> launch(BallLauncher::staticTypeName());
    launch.displayName("Ball Launcher");
    launch.property("target", &BallLauncher::target, &BallLauncher::setTarget)
        .displayName("Launch target ID");
    launch.property("initialSpeed", &BallLauncher::initialSpeed, &BallLauncher::setInitialSpeed)
        .displayName("Initial speed (m/s)").min(0.0);
    if (registrar.registerEditableComponent<BallLauncher>(launch.build()) ==
        bg2e::plugin::ComponentRegistrar::Result::Registered)
    {
        registrar.declareNoFileDependencies(BallLauncher::staticTypeName());
    }

    bg2e::reflection::TypeInfoBuilder<BallRemoval> remove(BallRemoval::staticTypeName());
    remove.displayName("Ball Removal");
    remove.property("launcher", &BallRemoval::launcher, &BallRemoval::setLauncher)
        .displayName("Launcher node ID");
    remove.property("despawnDelay", &BallRemoval::despawnDelay, &BallRemoval::setDespawnDelay)
        .displayName("Despawn delay (s)").min(0.0);
    if (registrar.registerEditableComponent<BallRemoval>(remove.build()) ==
        bg2e::plugin::ComponentRegistrar::Result::Registered)
    {
        registrar.declareNoFileDependencies(BallRemoval::staticTypeName());
    }
}

} // namespace workshop
```

In `plugin/src/ApplicationPlugin.cpp`, add `#include <BallZones.hpp>` beside `#include <LightTrigger.hpp>`. Keep the template’s Axis Rotate registration and the Light Trigger from part 1.
Add only the Ball Zones helper. Its two components serialize node IDs and
numeric settings, so both can use the same file dependency declaration as
Axis Rotate. The scene owns the visual and its model reference.

```cpp
void registerComponents(bg2e::plugin::ComponentRegistrar& registrar,
    const bg2e::plugin::PluginLoadContext&) override
{
    application::registerAxisRotate(registrar);
    workshop::registerLightTrigger(registrar);
    workshop::registerBallZones(registrar);
}
```

Close Composer and Player. From the Workshop project root, configure the same preset used in part 1 and deploy the common plugin. For example, on macOS with the Debug Xcode preset use the commands below. Substitute `linux-debug` or `windows-debug` on those platforms.

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug --target deploy_plugins
```

## 6. Wire the scene in Composer

Open Workshop's Composer and edit `content/scene/lamp/lamp.json`. Keep the starter Physics Domain's orientation, unit scale and downward gravity. The positions below are local to that domain. Adjust X and Z as necessary to stay over your floor and keep the two trigger volumes apart.

1. Select **Player**. Under **Character Controller → Trigger layers**, choose **Deactivate all**, then enable only **1**. On every other character controller and rigid body in the scene, clear **1** under **Trigger layers** to reserve it for the player. The launcher does this in code for the ball it creates.
2. Select **Physics Domain**, create a **Group**, name it **Launch target** and set its translation to `(1, 0.6, -4)`. Give it unit scale. Copy its **Node ID**. This position is the center of the ball, 0.6 m above a floor at Y = 0.
3. Select **Launch target** and create a **Sphere** child. Name it exactly **Ball visual**, leave it enabled, use the default sphere or another spherical mesh that fits above the floor, keep its node scale at one, and set its **local** translation to `(0, -4, 0)` to park it beneath the floor. Give it a bright material if you like. It supplies appearance only and needs no physics components. The launcher copies the drawable alone, so the launched ball starts at the marker regardless of the visual source's offset.
4. Under **Physics Domain**, create a group named **Launch zone** at `(0, 1, -4)`. Add **Trigger**, choose **Box**, set **Full box size (m)** to `(2, 2, 1)` and under **Detected layers** choose **Deactivate all**, then enable only **1**. Add **Ball Launcher** to this same node. Paste the target UUID into **Launch target ID** and leave **Initial speed (m/s)** at 5. Copy the **Launch zone** node ID.
5. Under the same domain create **Removal zone** at `(0, 1, -7)`. Add the same box Trigger and layer settings. Add **Ball Removal** and paste the **Launch zone** ID into **Launcher node ID**. This field identifies the node carrying Ball Launcher. The ball's own ID is generated at runtime. In the **Ball Removal** inspector, set **Despawn delay (s)** to `2.5` for this walkthrough.
6. Save the document. Ensure the Player's `defaultSimulationScene` still selects `lamp`, as configured in part 1. If you changed the startup configuration file, stage it again with the `stage_scene` target.

## 7. Follow one ball through its lifetime

Choose **Window → Workspace → Simulation**. Walk from the starter position toward negative Z. The lamp from part 1 still responds in its own zone. As you cross Launch zone, look just to your right. The ball should appear at the marker, rise, then land on the floor. With the default speed and gravity, the ascent takes roughly half a second. Increase the speed to 7 m/s in the editor for a taller arc.

Continue into Removal zone, then step out. With **Despawn delay (s)** set to 2.5, the ball should disappear at the first safe update roughly two and a half seconds after entry, even if you have already left the zone. Look for **Spawned Workshop ball** and **Removed Workshop ball** in the engine log. Walk back into Launch zone to launch the same prepared ball again. Press Escape to stop. Save the scene and repeat the route in Player.

| Observation | What to check |
|---|---|
| The engine log reports a missing target or visual and the launcher stays idle | Copy the target ID again. Verify that the enabled sphere is its direct child, is named exactly `Ball visual`, and has a loaded drawable. |
| Walking into a zone has no effect | The Trigger and plugin component belong on the same node. Check the box position and verify that **1** is enabled in both the zone’s **Detected layers** and the player’s **Character Controller → Trigger layers**. Leave the volume and enter it again. |
| The ball appears but is stationary or falls immediately | Check **Initial speed (m/s)** and the domain's gravity. A speed of zero intentionally drops the ball. |
| The ball rises but stays after entering Removal zone | Copy the ID of the node carrying **Ball Launcher** into **Launcher node ID**. Enter Removal zone after the ball has appeared. |
| Player shows the previous scene or lacks the new components | Check the selected simulation scene, save the Composer document and restart Player with the newly deployed plugin. |

For the deferred operation contracts and more component lifecycle examples, see the [component authoring guide](api/scene/Component.md#spawning-and-retiring-subtrees-during-playback). The domain's position and direction helpers are listed in the [PhysicsDomainComponent reference](api/scene/PhysicsDomainComponent.md).

Continue with [part 3 — Share models and prefabs](sdk_quickstart_part_3.md) to inspect the shared geometry, save a linked scene and reuse an animated assembly.
