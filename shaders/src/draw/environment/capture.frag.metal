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

#include <metal_stdlib>
using namespace metal;
#include "common.metal"
struct Params { float width, height, exposure; int face, sdr; uint firstRow; };
fragment float4 fragMain(float4 position [[position]], constant Params& p [[buffer(0)]],
    texturecube<float> source [[texture(0)]], sampler filter [[sampler(0)]])
{
    float2 uv = (position.xy + float2(0.0, float(p.firstRow))) / float2(p.width, p.height);
    float longitude = (uv.x - 0.5) * 2.0 * PI;
    float polar = uv.y * PI;
    float3 direction = p.face >= 0 ? cubeDirection(uint(p.face), uv)
        : float3(sin(polar)*cos(longitude), cos(polar), sin(polar)*sin(longitude));
    float3 rgb = source.sample(filter, direction, level(0)).rgb;
    if (p.sdr != 0)
    {
        rgb = clamp(rgb * exp2(p.exposure), 0.0, 1.0);
        rgb = select(1.055 * pow(rgb, float3(1.0/2.4)) - 0.055, 12.92 * rgb, rgb <= 0.0031308);
    }
    return float4(rgb, 1.0);
}
