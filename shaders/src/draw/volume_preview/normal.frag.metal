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

struct Input { float4 position [[position]]; float3 localPosition; };

fragment float4 fragMain(Input input [[stage_in]], bool frontFacing [[front_facing]])
{
    // Framebuffer Y increases downwards. Restore the triangle's winding.
    float3 normal = cross(dfdy(input.localPosition), dfdx(input.localPosition));
    normal = frontFacing ? normal : -normal;
    float lengthSquared = dot(normal, normal);
    normal = lengthSquared > 0.0 ? normal * rsqrt(lengthSquared) : float3(0.0);
    return float4(normal * 0.5 + 0.5, 1.0);
}
