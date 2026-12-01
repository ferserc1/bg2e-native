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
layout(location = 0) in vec3 localPosition;
layout(location = 0) out vec4 outputColor;

void main()
{
    // Framebuffer Y increases downwards. Restore the triangle's winding.
    vec3 normal = cross(dFdy(localPosition), dFdx(localPosition));
    normal = gl_FrontFacing ? normal : -normal;
    float lengthSquared = dot(normal, normal);
    normal = lengthSquared > 0.0 ? normal * inversesqrt(lengthSquared) : vec3(0.0);
    outputColor = vec4(normal * 0.5 + 0.5, 1.0);
}
