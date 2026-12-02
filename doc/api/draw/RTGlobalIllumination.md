# RTGlobalIllumination

`<bg2e/draw/pipeline/RTGlobalIllumination.hpp>` provides a public Device-backed diffuse GI pass, also included by draw/all.hpp. It is a component of the production draw API.

```cpp
auto gi = std::make_shared<bg2e::draw::pipeline::RTGlobalIllumination>();
gi->setEnabled(true);
gi->setSampleCount(4);
gi->setBounceCount(2);
configuration.globalIllumination = gi;
configuration.indirectLighting = bg2e::draw::IndirectLightingMode::GlobalIllumination;
```

RendererDeferred creates an enabled default when no component is injected, and RendererConfiguration defaults the indirect mode to GlobalIllumination. This requests GI; it does not guarantee device/shader support. Check available/status and usesGlobalIllumination(); unsupported execution preserves the requested mode and falls back to ordinary IBL/baked arithmetic. An injected pass or explicit setting/mode overrides these defaults. Configure an injected RTGIConfiguration with the deployed shaderRoot, optional shared utils::BlueNoise and compatible native shaderPrefix before initialization. Its interface is draw.rtgi.v3 (Vulkan specialization ID0 and Metal image/sampler argument-record buffers8/9). Lifecycle/prepare/record/availability/outputExtent are virtual for compatible replacement. globalIllumination() exposes the component; usesGlobalIllumination() reports graph capability, independently of enabled() and the requested mode. setIndirectLightingMode selects IBL, AmbientOcclusion or GlobalIllumination, preserving both effects' settings. Mutate at synchronized application boundaries and request a scene frame; call invalidateHistories() after discontinuous application edits; the renderer coordinates its effect and SDK state.

Settings expose sampleCount (1..64), bounceCount (1..8), shadowSamples (1..64), positive finite bias/maxDistance, quality, useShadows and useBlueNoise. Active recording requires maxDistance > 2*bias. Quality reuses Low/Medium/High/Ultra scales 1/3, 1/2, 2/3 and 1, independently of renderer resolution. The renderer detects quality target changes.

Standalone clients initialize a Device/backend/slot count, prepare a retired slot with a RenderQueue or compatible TracingSnapshot, then record RTGIContext. Context supplies SurfaceInputs, output, LightUniforms and retained EnvironmentResources. Both camera-depth and explicit position/normal/coverage profiles use the [RTAO surface contract](RTAmbientOcclusion.md). Output must be sampled/storage/color-attachment RGBA16_SFLOAT at outputExtent(surface.extent()). RGB is linear incoming diffuse radiance normalized by PI, before receiver albedo; alpha one marks a valid estimate. Uncovered, disabled, unavailable or empty-scene output is zero with alpha zero. A valid black signal still has alpha one.

GI replaces the diffuse IBL term when valid. Specular IBL, sheen, receiver material AO, baked multiplier, direct light and emission remain in their existing composition. GI mode suppresses live RTAO without changing its requested settings. Invalid/unavailable GI restores the ordinary IBL/baked path. Baked-presence policy is explicit [IndirectTextureMode](BakedIndirectMaps.md):
fragments drawn with a baked-mode material bypass live AO/GI; baked GI preserves specular IBL/reflections.

Vulkan uses iterative raygen transport with miss/closest-hit/any-hit and recursion depth one; Metal uses compute with nearest committed intersections. Both evaluate shared material tables at LOD0, albedo UV/cutout, scalar emission channels, geometric hit normals, and participating lights. LightData.flags.w is the existing affectsReflections participation bit, matching the production GI light selection. Blended transmission and normal-map GI hit shading are outside this baseline. Available profiles require native execution, nonuniform material arrays and HDR storage support. status() records unavailable initialization diagnostics; requested settings remain intact.

Each path traces up to `bounceCount` segments. A ray miss within the configured
`maxDistance` adds the environment irradiance cubemap sampled in the ray
direction, divided by π and weighted by path throughput. This includes rays
that reach the distance limit without a hit. Each surface hit contributes
emission and direct light, with visibility evaluated when shadows are enabled,
and multiplies the throughput for the next segment by the surface albedo.
A path that hits a surface on its final segment ends after evaluating that
surface's contribution. Environment lighting enters the estimate only through
a ray miss.

Each prepared slot retains its snapshot and each invocation retains uniforms/descriptors/noise/environment through completion. Caller-owned surface/output images must also survive completion. A shared snapshot must match Device and the exact selected capacity, clamped to 16384 and native budgets after reservations; AO and GI may select different capacities because GI reserves extra environment resources. reset/cleanup drain at stopped boundaries; call cleanup before destroying the Device. [Temporal histories](TemporalAccumulator.md) handle GI independently; [spatial filtering](DenoiseFilter.md) is available after temporal accumulation.

See [shared tracing contracts](TracingSceneResources.md) and the [manual fixture](../../../tests/draw/rtgi/README.md). Compilation and runtime validation belong to the project lead.

RendererDeferred now coordinates effect and SDK resets through invalidateHistories(); resetUpscaler() forwards to it for existing adapters. See [temporal invalidation and ownership](TemporalAccumulator.md).

RendererDeferred applies the optional public [DenoiseFilter](DenoiseFilter.md) after temporal resolution and before lighting; filtered output is separate from temporal history.

## Live controls and current use

Both existing examples expose this component through the live [settings catalog](Settings.md).
Compatible replacement metadata must return its matching settingsInstance address.
Requested enabled/settings remain serializable independently of availability/status;
check graph selection as well. [SurfaceInputs](SurfaceInputs.md) and
[TracingSceneResources](TracingSceneResources.md) describe reusable inputs/owners.
Device must outlive retained results/snapshots. No UI, exact bake-average or
headless application scheduler is implicitly created by a standalone effect.

Invocation uniforms and surface set0 use [retired temporary storage](TemporaryResourcePool.md)
keyed by slot/invocation ordinal, layout and uniform size. Each live invocation
keeps distinct storage; only retired unreferenced leases are reused. Exact native
binding tuples skip descriptor updates, while uniforms are uploaded each call.
Tracing scene set1 and immutable material arrays set2 retain their existing owners.
Use setPoolingEnabled(false) for fresh-invocation diagnostics and poolStatistics()
for current retention, at a synchronized update boundary.


## Downstream GI filtering and reconstruction

`RTGlobalIllumination::record` writes the raw estimate. With the built-in
GBuffer/RTGI pair, `RendererDeferred` calls [À-Trous](GIAtrousFilter.md) at
GI extent and [guided upsampling](GIUpsampling.md) when GI is smaller than
the internal G-buffer. Temporal accumulation and display denoising follow.
Both compute stages are renderer-owned and independent of output-size
FSR/MetalFX reconstruction. The bake executor accumulates raw RTGI and the
built-in composition pass filters the completed mean. See the
[À-Trous architecture](../../architecture/a-trous-gi.md).
