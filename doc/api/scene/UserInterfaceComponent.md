# UserInterfaceComponent

[Public header](../../../lib/include/bg2e/scene/UserInterfaceComponent.hpp) · [Scene format](../db/DrawableSceneFormat.md#ui-panels) · [Interaction station](UIInteractionComponent.md)

Add **User Interface** to a node in Composer or include
`<bg2e/scene/UserInterfaceComponent.hpp>` and attach a
`bg2e::scene::UserInterfaceComponent`. The registered scene type is
`UserInterface`. Use a separate node for each screen. The panel is centered
in the local XY plane with its front facing +Z. Position it with the node's
transform. Its UV origin is at the top left.

| Property | Default | Meaning |
|---|---:|---|
| `width` | 0.4 | Local width in engine units |
| `height` | 0.3 | Local height in engine units |
| `pixelsPerUnit` | 2000 | Pixels per local unit along both axes |
| `uiScale` | 1 | Scale of text, widget padding and spacing, minimum 0.1 |
| `updateDistance` | 5 | Maximum camera distance in world units, or zero for unlimited updates |

`textureSize()` rounds each dimension multiplied by the pixel density. A
0.1 × 0.2 panel at the default density uses 200 × 400 pixels. Scaling a node
changes its world size while keeping that resolution. Invalid drafts retain
the last valid dimensions.

Set **UI Scale** in Composer or call `setUiScale(1.5f)` for larger controls.
The requested value is saved. Rendering caps text and spacing together at
ImGui’s maximum font size (512 pixels with the bundled version).
Each screen has its own scale, independent of Composer's interface preferences.
The quad and texture keep their dimensions. Larger controls leave less room
for content. For custom layouts, multiply explicit pixel sizes by `uiScale()`.
Text and button measurements from `bg2e::ui::Layout` already include scaling.

The windowed deferred renderer prepares resources before queue extraction.
It updates panels before the scene samples their textures. The first frame
inside the camera frustum paints the panel even beyond the distance limit.
Later frames measure the distance to the nearest point on the transformed
panel. A distant panel stays visible with its last image. The frustum check
does not test occlusion by other meshes.

## C++ configuration and resources

The component derives from [DrawableRenderComponent](DrawableRenderComponent.md).
Each property has a getter with the same name as the field and a float setter.

```cpp
auto panel = std::make_shared<bg2e::scene::UserInterfaceComponent>();
panel->setWidth(0.1f);
panel->setHeight(0.2f);
panel->setPixelsPerUnit(2000.0f);
panel->setUiScale(1.5f);
panel->setUpdateDistance(5.0f);
node->addComponent(panel);
const auto pixels = panel->textureSize(); // glm::uvec2(200, 400)
```

Use positive finite dimensions and density that round to at least one pixel
on each axis. Drag **UI Scale** or double-click to type an exact value.
The renderer prepares the mesh and texture before extracting the draw queue.
For custom integration, call `prepareResources(draw::Engine&)` at a stopped
resource boundary. It returns true when resources changed. False can mean
the resources were already current or preparation could not proceed.
`releaseResources()` drops the target and resets the panel for a fresh paint.

Pixel density determines the texture size. The scene renderer still projects
the quad at its internal resolution, so upscaling can affect apparent sharpness.
See [panel rendering](../../architecture/MainLoop_render_draw_gpu.md#rendering-panels-to-textures).

## C++ customization

The base panel draws a centered greeting, counter and increment button.
Override `onDrawUI` to replace the contents of the panel window. Use
[LabelGenerator](../ui/LabelGenerator.md) for controls and
`bg2e::ui::Text` for ordinary text. The renderer owns the window and context.

```cpp
void StatusScreen::onDrawUI(bg2e::ui::LabelGenerator& label)
{
    bg2e::ui::Text::text("Cooling system");
    bg2e::ui::Button::checkBox(label("Pump", "pump"), &_pumpEnabled);
}
```

Register a unique component type for each plugin. Implement `clone()` to
return the derived type. The protected base copy constructor copies the
configuration and creates a detached panel with a fresh identifier and mesh.
The built-in counter and GPU resources start fresh. Call
`UserInterfaceComponent::registerProperties(type)` from the plugin's
reflection builder to expose the five fields in Composer, or omit this call
for a fixed configuration. Keep simulation logic outside the drawing callback
because the renderer can skip updates. Scene files store the configuration
and regenerate the texture at runtime.

## Interaction during simulation

Add [**UI Interaction**](UIInteractionComponent.md) to a separate node in the
player's physics domain. Place the center of the box at the desired eye
position, including for a seated station. The camera looks straight at the
rectangle on the local −Z face. Arrange the screens with their +Z faces towards
the station. Screens can belong to independent nodes or prefabs. A regular
trigger on the station node can still control other behaviors.

See [station settings and activation](UIInteractionComponent.md#configure-a-station)
for the box size, transition duration, free look key and player requirements.
The [Composer walkthrough](../../apps/composer/simulation.md#build-an-interaction-station)
gives an example with explicit node positions.

During simulation the active player's character starts the transition on
entry. Once seated, the closest front-facing panel under the cursor receives
the pointer. Only panels within their update distance participate. Other scene
meshes do not block picking. A focused text field can receive keyboard input
as the pointer moves. Holding the free look key suspends panel input. Release
the key to keep the new orientation and use the pointer again.

Escape returns the player and camera to their entry transforms, even during
the approach. Leave and re-enter the box to engage it again. Use
`UIInteractionComponent::active(scene)` to query the station and
`acceptsPanelInput()` to check availability. The explicit `release()` method
dismisses the station immediately at the current character position.
Editing continues to show previews.
See [interaction stations](../../architecture/physics.md#ui-interaction-stations)
for the player and cursor lifecycle.
