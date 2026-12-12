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

#version 450
struct Stroke { vec4 endpoints; vec4 offset; };
layout(std430, set = 0, binding = 0) readonly buffer Segments { Stroke strokes[]; };
layout(push_constant) uniform Appearance { vec4 color; } appearance;
layout(location = 0) out vec4 color;

void main()
{
    Stroke segment = strokes[gl_InstanceIndex];
    int i = gl_VertexIndex;
    bool endPoint = i == 1 || i == 4 || i == 5;
    bool positive = i == 2 || i == 3 || i == 5;
    vec2 position = endPoint ? segment.endpoints.zw : segment.endpoints.xy;
    position += positive ? segment.offset.xy : -segment.offset.xy;
    gl_Position = vec4(position, 0.5, 1.0);
    color = appearance.color;
}
