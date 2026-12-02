# GIAtrousFilter internal API

`bg2e::draw::pipeline::GIAtrousFilter` is a private engine compute phase
shared by `RendererDeferred` and `LightmapCompositionPass`. Its declarations
and implementation live in
[GIAtrousFilter.hpp](../../../lib/src/bg2e/draw/pipeline/GIAtrousFilter.hpp) and
[GIAtrousFilter.cpp](../../../lib/src/bg2e/draw/pipeline/GIAtrousFilter.cpp).
See [algorithm and pipeline placement](../../architecture/a-trous-gi.md).

| Entry point | Contract |
|---|---|
| Constructor | Takes the device, backend, shader root and a fixed `Profile::Camera` or `Profile::Atlas`. Loads the corresponding native compute pipeline. |
| `record` | Takes an active command recording outside any render/compute scope, a fresh `Invocation`, a sampled/storage signal and the profile's guides. Schedules four dispatches and leaves filtered radiance in the signal in shader-read layout. |
| `Invocation` | Owns one scratch image and four temporary uniform/resource-set leases. The owning frame slot retains it through GPU retirement. |
| `collect` | Collects retired temporary leases after the caller has released the completed slot's invocations. |

All inputs belong to the same device. The caller supplies receiver guides for
the same surface as the input signal. The camera profile takes an RGBA16F
signal, encoded normals, camera depth and the inverse jittered view-projection.
Guides can be larger than the GI signal. The atlas profile takes an RGBA32F
mean, signed world normals, world positions and an R32_UINT chart image at
signal extent. Atlas reconstruction does not use the matrix. RGB is linear
radiance, and alpha greater than 0.5 indicates a valid sample.

## Native dispatch

The 96-byte uniform block contains the inverse view-projection, a UVec4 with
guide width/height followed by signal width/height, and a UVec4 whose first
component is tap spacing. The shader bounds-checks the rounded-up 16×16
dispatch. Reads use integer texels.

| Resource | Vulkan set 0 binding | Metal index |
|---|---:|---|
| Uniforms | 0 | Buffer 1 |
| Nearest sampler | 1 | Sampler 0 (Vulkan uses it for texel fetches) |
| Signal input | 2 | Texture 0 |
| Normal | 3 | Texture 1 |
| Depth or position | 4 | Texture 2 |
| Signal output | 5 | Texture 3 |
| Chart IDs (atlas only) | 6 | Texture 4 |

| Shader source | Role |
|---|---|
| Camera entry ([GLSL](../../../shaders/src/draw/gi_denoise/atrous.comp.glsl), [Metal](../../../shaders/src/draw/gi_denoise/atrous.comp.metal)) | `draw/gi_denoise/atrous` produces RGBA16F. |
| Atlas entry ([GLSL](../../../shaders/src/bake/composition/atrous.comp.glsl), [Metal](../../../shaders/src/bake/composition/atrous.comp.metal)) | `bake/composition/atrous` produces RGBA32F. |
| Resource adapters ([GLSL](../../../shaders/src/draw/lib/gi_atrous.glsl), [Metal](../../../shaders/src/draw/lib/gi_atrous.metal)) | Declare native bindings, finite-value helpers and typed loads/stores. |
| [Shared kernel](../../../shaders/src/draw/lib/gi_atrous_kernel.glsl) | Evaluates the weights and profile-specific rejection. Its φ constants are source-level tuning values. |
| Camera guide helpers ([GLSL](../../../shaders/src/draw/lib/camera_surface.glsl), [Metal](../../../shaders/src/draw/lib/camera_surface.metal)) | `giReceiverPixel` maps a signal texel to its receiver. `cameraWorldHomogeneous` returns the homogeneous world position; callers validate it and divide by W. Also used by RTGI and the joint bilateral stage. |
| Bake mean ([GLSL](../../../shaders/src/bake/composition/gi_mean.comp.glsl), [Metal](../../../shaders/src/bake/composition/gi_mean.comp.metal)) | Divides completed sums by count for covered texels and stores validity in alpha. |
| Bake multiplier ([GLSL](../../../shaders/src/bake/composition/gi_multiplier.comp.glsl), [Metal](../../../shaders/src/bake/composition/gi_multiplier.comp.metal)) | Converts the filtered mean to the existing environment-relative lightmap signal. |

See the [bake composition API](../bake/LightmapOutput.md#composition-and-dilation)
for final multiplier format and dilation.
