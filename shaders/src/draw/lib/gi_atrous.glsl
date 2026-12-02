/*
 *    business grade graphic engine (bg2 engine)
 *    Copyright (C) 2026  Fernando Serrano Carpena
 *
 *    This program is free software: you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, either version 3 of the License, or
 *    (at your option) any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

// Based on "Edge-Avoiding À-Trous Wavelet Transform for fast Global
// Illumination Filtering" (HPG 2010) by Holger Dammertz, Daniel Sewtz,
// Johannes Hanika, and Hendrik P.A. Lensch.
// Filters only linear indirect GI using geometric guides, without receiver
// albedo. The atlas variant also isolates UV charts.

#define ATROUS_KERNEL_VALUES float[5](0.0625, 0.25, 0.375, 0.25, 0.0625)
#define F3 vec3
#define F4 vec4
#define I2 ivec2
#define FINITE_BITS(v) floatBitsToUint(v)
layout(local_size_x=16, local_size_y=16, local_size_z=1) in;
layout(std140, set=0, binding=0) uniform AtrousParameters {
    mat4 inverseViewProjection;
    uvec4 extent;
    uvec4 parameters;
} data;
layout(set=0, binding=1) uniform sampler nearestSampler;
layout(set=0, binding=2) uniform texture2D signalImage;
layout(set=0, binding=3) uniform texture2D normalImage;
#define READ_SIGNAL(p) texelFetch(sampler2D(signalImage,nearestSampler),p,0)
#define READ_NORMAL(p) texelFetch(sampler2D(normalImage,nearestSampler),p,0).xyz
#define WRITE_SIGNAL(v) imageStore(outputImage,pixel,v)
#if ATROUS_ATLAS
layout(set=0, binding=4) uniform texture2D positionImage;
layout(set=0, binding=5, rgba32f) uniform writeonly image2D outputImage;
layout(set=0, binding=6) uniform utexture2D chartImage;
#define READ_POSITION(p) texelFetch(sampler2D(positionImage,nearestSampler),p,0).xyz
#define READ_CHART(p) texelFetch(usampler2D(chartImage,nearestSampler),p,0).r
#else
#include "camera_surface.glsl"
layout(set=0, binding=4) uniform texture2D depthImage;
layout(set=0, binding=5, rgba16f) uniform writeonly image2D outputImage;
#define READ_DEPTH(p) texelFetch(sampler2D(depthImage,nearestSampler),p,0).r
#endif

bool atrousFinite(float value)
{
    return (FINITE_BITS(value) & 0x7f800000u) != 0x7f800000u;
}

bool atrousFinite3(F3 value)
{
    return atrousFinite(value.x) && atrousFinite(value.y) && atrousFinite(value.z);
}

void main()
{
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
#include "gi_atrous_kernel.glsl"
}
