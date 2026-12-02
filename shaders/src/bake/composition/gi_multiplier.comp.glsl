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

#version 450
layout(set=0,binding=0,std140) uniform Parameters { uvec4 parameters; };
layout(set=0,binding=1) uniform sampler nearestSampler;
layout(set=0,binding=2) uniform texture2D input0;
#define READ0(p) texelFetch(sampler2D(input0,nearestSampler),p,0)
layout(set=0,binding=3) uniform utexture2D input1;
#define READ1(p) texelFetch(usampler2D(input1,nearestSampler),p,0)
layout(set=0,binding=4) uniform texture2D input2;
#define READ2(p) texelFetch(sampler2D(input2,nearestSampler),p,0)
layout(set=0,binding=5) uniform texture2D input3;
#define READ3(p) texelFetch(sampler2D(input3,nearestSampler),p,0)
layout(set=0,binding=6) uniform textureCube input4;
layout(set=0,binding=8) uniform sampler environmentSampler;
#define ENV(n) textureLod(samplerCube(input4,environmentSampler),n,0.0).rgb
#define NAN_VALUE uintBitsToFloat(0x7fc00000u)
layout(set=0,binding=7,rgba32f) uniform writeonly image2D output0;
#define WRITE0(v) imageStore(output0,p,v)
bool finite3(vec3 v)
{
    return !any(isnan(v)) && !any(isinf(v));
}
layout(local_size_x=16,local_size_y=16,local_size_z=1) in;
void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    int width = imageSize(output0).x, height = imageSize(output0).y;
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
