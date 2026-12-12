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
struct Stroke { float4 endpoints; float4 offset; };
struct Output { float4 position [[position]]; float4 color; };

vertex Output vertMain(uint i [[vertex_id]], uint instance [[instance_id]],
    constant float4& color [[buffer(1)]], const device Stroke* strokes [[buffer(2)]])
{
    Stroke segment = strokes[instance];
    bool endPoint = i == 1 || i == 4 || i == 5;
    bool positive = i == 2 || i == 3 || i == 5;
    float2 position = endPoint ? segment.endpoints.zw : segment.endpoints.xy;
    position += positive ? segment.offset.xy : -segment.offset.xy;
    return Output{float4(position, 0.5, 1.0), color};
}
