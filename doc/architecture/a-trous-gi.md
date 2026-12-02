# Edge-avoiding À-Trous filtering for indirect GI

bg2 engine uses the spatial smoothing stage from *Edge-Avoiding À-Trous Wavelet
Transform for fast Global Illumination Filtering*, by Holger Dammertz, Daniel
Sewtz, Johannes Hanika and Hendrik P.A. Lensch (High Performance Graphics, 2010).
The paper describes filtering a noisy ray-traced image with weights from
radiance, surface normals and world positions. The engine filters only the
linear HDR diffuse indirect signal. The material response along the bounce path
is already in the estimate, and receiver albedo enters later at lighting
composition. Direct illumination, reflections and AO use their own paths.
[Original paper](https://doi.org/10.2312/EGGH/HPG10/067-075).

## Filtering at the signal's resolution

Each pass evaluates the outer product of the one-dimensional kernel
`[1, 4, 6, 4, 1] / 16`. For a center texel and a tap, the shader multiplies
that spatial coefficient by exponential weights for normal angle, position and
RGB radiance difference. The next estimate is the weighted sum divided by the
weight sum. Each pass reads the previous pass's estimate. The four passes
sample at texel spacings of 1, 2, 4 and 8, widening support while keeping the
same 5×5 set of offsets per pass. The implementation uses the final smoothed
estimate directly.

The position term uses the larger of the two absolute projections of the
world-space displacement onto the center and tap normals. This lets points on
the same plane remain compatible at grazing angles. The radiance term uses the
RGB difference scaled by the largest absolute channel of the two estimates,
with a floor of 0.25. This gives the weighting a local HDR scale. Out-of-bounds
taps and invalid samples are excluded. The center retains its validity, so a
missing sample stays missing and valid black can contribute to the average.

The shared kernel defines `PHI_NORMAL = 0.1`, `PHI_RADIANCE = 0.8` and
`PHI_POSITION = 0.05` in scene units for camera GI or `0.5` in local texel
footprints for the atlas. These are engine tuning values. Larger φ values
weaken the corresponding exponential penalty. The atlas also has hard
geometry gates. See the [shared shader kernel](../../shaders/src/draw/lib/gi_atrous_kernel.glsl).

## Deferred camera path

`RTGI → À-Trous at GI extent → joint bilateral upsampling if needed → temporal accumulation → display denoise → lighting`

À-Trous runs for the built-in G-buffer and RTGI pair, including when GI quality
already matches the internal resolution. For each GI texel, the shader maps its
center to an integer G-buffer texel with the same mapping as RTGI. It reads
the full-resolution normal and depth directly with `texelFetch` in Vulkan GLSL
or `read` in Metal. It reconstructs a world position from that G-buffer
texel's center, zero-to-one depth and the inverse jittered view-projection.
RTGI, À-Trous and joint bilateral upsampling share the mapping and reconstruction
helper. This keeps surface associations consistent at odd extents as well.

The opaque and shared transparent domains each use their corresponding
receiver depth and normals. The upsampler uses the denoised low-resolution
estimate to reconstruct the current sample at internal resolution. Temporal
accumulation sees that reconstructed current estimate. Full-image
reconstruction and tone mapping occur later. See the
[deferred rendering model](../deferred_render_model.md) and
[GI upsampling reference](../api/draw/GIUpsampling.md).

## Lightmap path

`UV RTGI → exact-count accumulation → RGBA32F radiance mean → chart-isolated À-Trous → environment-relative multiplier → dilation`

The built-in composition pass filters the completed mean once per bake.
The UV surface projection already provides signed world normals, world
positions, coverage and chart IDs at atlas resolution. Valid taps require a
nonzero chart matching the center. For the atlas, the shader estimates the
local footprint as the smallest positive world distance to an immediate
same-chart neighbor. It rejects taps across folds or discontinuities using
normal alignment, tangent-plane separation and a distance limit that grows
with the pass spacing. If the center has no usable footprint it keeps its
radiance. Raw sums and counts remain available to the accumulator and its
diagnostics.

Filtering before division by the environment reference means the radiance
weights compare incoming light, even when the reference differs across
receivers. Chart dilation then extends each finished multiplier into padding.
The built-in AO path skips À-Trous. Explicit custom composition prefixes keep
the v1 multiplier-space filtering contract. See
[lightmap composition and dilation](../api/bake/LightmapOutput.md#composition-and-dilation).

## GPU ownership

Camera GI uses RGBA16F and the lightmap mean uses RGBA32F. Both alternate their
signal image and one same-format scratch image. Four passes leave the filtered
result in the input image. The bake reuses scratch for the multiplier once
À-Trous has finished reading it. Each dispatch has distinct bindings and
uniforms. GPU transitions order reads and writes, and frame-slot leases keep
the resources alive until the recorded work retires. See the
[internal GI À-Trous API reference](../api/draw/GIAtrousFilter.md).
