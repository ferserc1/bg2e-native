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

See the [CPU regression probe](../../../tests/physics/world.cpp), [architecture](../../architecture/physics.md) and [Composer walkthrough](../../apps/composer/simulation.md).
