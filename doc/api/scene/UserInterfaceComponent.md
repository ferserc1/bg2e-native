# UserInterfaceComponent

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
| `updateDistance` | 5 | Maximum camera distance in world units, or zero for unlimited updates |

`textureSize()` rounds each dimension multiplied by the pixel density. A
0.1 × 0.2 panel at the default density uses 200 × 400 pixels. Scaling a node
changes its world size while keeping that resolution. Invalid drafts retain
the last valid dimensions.

The windowed deferred renderer prepares resources before queue extraction.
It updates panels before the scene samples their textures. The first frame
inside the camera frustum paints the panel even beyond the distance limit.
Later frames measure the distance to the nearest point on the transformed
panel. A distant panel stays visible with its last image. The frustum check
does not test occlusion by other meshes.

## C++ customization

The base panel draws a centered greeting, counter and increment button.
Override `onDrawUI` to replace the contents of the panel window. Use
[LabelGenerator](../ui/Group.md#labelgenerator) for controls and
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
reflection builder to expose the four fields in Composer, or omit this call
for a fixed configuration. Keep simulation logic outside the drawing callback
because the renderer can skip updates. Scene files store the configuration
and regenerate the texture at runtime.

The drawing pass currently provides visual previews only. Pointer and keyboard
routing for simulation are separate from this component's drawing contract.
