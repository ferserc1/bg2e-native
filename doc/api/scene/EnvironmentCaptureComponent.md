# EnvironmentCaptureComponent

`bg2e::scene::EnvironmentCaptureComponent` exports the scene radiance seen from its owner's world-space position. The six cameras look along fixed world axes. Move the node to choose the capture point. The scene's active Environment supplies sky and lighting, while the capture component holds its own ray-traced GI and reflection settings. Composer displays a dedicated capture gizmo. [Public header](../../../lib/include/bg2e/scene/EnvironmentCaptureComponent.hpp)

## Authored settings and outputs

| Serialized field | Default | Meaning |
| --- | --- | --- |
| `asset` | `"panorama"` | A 2:1 equirectangular image, or `"faces"` for six square images. |
| `format` | `"hdr"` | Radiance HDR with linear RGB, or `"sdr"` for PNG with clamped, sRGB-encoded color. |
| `directory`, `baseName` | Empty directory, `"environment"` | Export requires an existing directory and a single filename stem. |
| `faceSize` | 512 | Face width and height in pixels. Accepted range is 1–8192, subject to device limits and available memory. |
| `nearPlane`, `farPlane` | 0.1, 1000 | Capture clipping distances. The near plane must be positive and the finite far plane must exceed it. |
| `globalIllumination`, `reflections` | Both enabled. GI defaults to Low, four samples and four bounces. Reflections default to Medium and four samples. | Each group stores its enable flag, quality, sampling and ray settings. GI includes bounce count. Reflections include maximum roughness and roughness spread. |

With the defaults, panorama export writes `environment.hdr` at 2048 × 1024. With face size *N*, a panorama measures *4N × 2N*. Face export uses suffixes `_px`, `_nx`, `_py`, `_ny`, `_pz`, `_nz` in positive and negative X, Y, Z order, each at *N × N*. The component type name in scene data is `EnvironmentCapture`. Saving the scene serializes these settings. The **Export Assets...** action writes the images. [Reflection metadata](../../../lib/src/bg2e/scene/reflection/EnvironmentCaptureComponentReflection.cpp)

## Calling the component

Attach the component to a node in a scene with a root and call `loadResources(draw::Engine&)` during normal resource realization. A cloned component must be attached and bound to its engine before use.

- `exportAssets()` drives the complete job synchronously and propagates errors to the caller.
- `beginExport()` prepares the renderer and returns a `std::unique_ptr<EnvironmentExport>`. Keep the engine and scene resources valid through job destruction. Call `advance()` on the graphics thread. On `Present`, display `message()` and `progress()`. On `WaitingForGpu`, yield to the event loop and poll again. On `Complete`, publication has finished. Handle exceptions from both preparation and advancement.

Both entry points use the same capture, conversion and publication code. Composer supplies the snapshot and exclusive editor lifecycle around the incremental entry point. [Composer operation lifecycle](../../architecture/composer_blocking_operations.md)
