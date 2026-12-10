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

struct Outline {
    float4 color;
    int4 thickness;
};

fragment float4 fragMain(float4 position [[position]], texture2d<float, access::read> pickIds [[texture(0)]],
    constant Outline& outline [[buffer(0)]])
{
    int2 pixel = int2(position.xy);
    if (any(pickIds.read(uint2(pixel)).rgb != float3(0)))
    {
        discard_fragment();
    }
    int2 last = int2(pickIds.get_width(), pickIds.get_height()) - 1;
    int radius = outline.thickness.x;
    for (int y = -radius; y <= radius; ++y)
    {
        for (int x = -radius; x <= radius; ++x)
        {
            int2 neighbor = clamp(pixel + int2(x, y), int2(0), last);
            if (any(pickIds.read(uint2(neighbor)).rgb != float3(0)))
            {
                return outline.color;
            }
        }
    }
    discard_fragment();
    return float4(0);
}
