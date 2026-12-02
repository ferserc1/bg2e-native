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
// Filters only linear indirect GI using camera depth or chart-isolated UV
// surface positions as geometric guides, without receiver albedo.

#include <metal_stdlib>
using namespace metal;
#define vec3 float3
#define vec4 float4
#define uvec2 uint2
#define uvec4 uint4
#define ivec2 int2
#define NAN_VALUE as_type<float>(0x7fc00000u)
#define READ0(p) input0.read(uint2(p))
#define READ1(p) input1.read(uint2(p))
#define READ2(p) input2.read(uint2(p))
#define READ3(p) input3.read(uint2(p))
#define ENV(n) input4.sample(environmentSampler,n,level(0.0)).rgb
#define WRITE0(v) output0.write(v,pixel)
bool finite3(float3 v)
{
    return all(isfinite(v));
}
kernel void compMain(uint2 pixel [[thread_position_in_grid]],
    constant uint4& parameters [[buffer(1)]],
    sampler nearestSampler [[sampler(0)]],
    texture2d<float,access::read> input0 [[texture(0)]],
    texture2d<uint,access::read> input1 [[texture(1)]],
    texture2d<float,access::read> input2 [[texture(2)]],
    texture2d<float,access::read> input3 [[texture(3)]],
    texturecube<float> input4 [[texture(4)]],
    sampler environmentSampler [[sampler(1)]],
    texture2d<float,access::write> output0 [[texture(5)]])
{
    int2 p = int2(pixel);
    int width = int(output0.get_width()), height = int(output0.get_height());
    if (p.x >= width || p.y >= height)
    {
        return;
    }
    vec3 result = vec3(1.0);
    uint count = READ1(p).r;
    if (READ2(p).r > 0.5 && count != 0u)
    {
        result = READ0(p).rgb;
        vec3 n = READ3(p).xyz;
        vec3 reference = ENV(normalize(n))/3.14159265359;
        if (!finite3(reference) || min(reference.x,min(reference.y,reference.z)) < 0.0)
        {
            result = vec3(NAN_VALUE);
        }
        else
        {
            result = vec3(reference.x == 0.0 ? 0.0 : result.x/reference.x,
                reference.y == 0.0 ? 0.0 : result.y/reference.y,
                reference.z == 0.0 ? 0.0 : result.z/reference.z);
        }
    }
    WRITE0(vec4(result,1.0));
}
