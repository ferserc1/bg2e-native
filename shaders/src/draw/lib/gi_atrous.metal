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

struct AtrousParameters {
    float4x4 inverseViewProjection;
    uint4 extent;
    uint4 parameters;
};
#define ATROUS_KERNEL_VALUES {0.0625, 0.25, 0.375, 0.25, 0.0625}
#define F3 float3
#define F4 float4
#define I2 int2
#define FINITE_BITS(v) as_type<uint>(v)
#define READ_SIGNAL(p) signalImage.read(uint2(p))
#define READ_NORMAL(p) normalImage.read(uint2(p)).xyz
#define WRITE_SIGNAL(v) outputImage.write(v,uint2(pixel))
#if ATROUS_ATLAS
#define READ_POSITION(p) positionImage.read(uint2(p)).xyz
#define READ_CHART(p) chartImage.read(uint2(p)).r
#else
#include "camera_surface.metal"
#define READ_DEPTH(p) depthImage.read(uint2(p))
#endif

bool atrousFinite(float value)
{
    return (FINITE_BITS(value) & 0x7f800000u) != 0x7f800000u;
}

bool atrousFinite3(F3 value)
{
    return atrousFinite(value.x) && atrousFinite(value.y) && atrousFinite(value.z);
}

kernel void compMain(uint2 threadPixel [[thread_position_in_grid]],
    constant AtrousParameters& data [[buffer(1)]],
    texture2d<float, access::read> signalImage [[texture(0)]],
    texture2d<float, access::read> normalImage [[texture(1)]],
#if ATROUS_ATLAS
    texture2d<float, access::read> positionImage [[texture(2)]],
    texture2d<uint, access::read> chartImage [[texture(4)]],
#else
    depth2d<float> depthImage [[texture(2)]],
#endif
    texture2d<float, access::write> outputImage [[texture(3)]])
{
    int2 pixel = int2(threadPixel);
#include "gi_atrous_kernel.glsl"
}
