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
#extension GL_EXT_samplerless_texture_functions : require

layout(set = 0, binding = 0) uniform texture2D pickIds;
layout(push_constant) uniform Outline { vec4 color; ivec4 thickness; } outline;
layout(location = 0) out vec4 color;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    if (any(notEqual(texelFetch(pickIds, pixel, 0).rgb, vec3(0))))
    {
        discard;
    }
    ivec2 last = textureSize(pickIds, 0) - 1;
    int radius = outline.thickness.x;
    for (int y = -radius; y <= radius; ++y)
    {
        for (int x = -radius; x <= radius; ++x)
        {
            ivec2 neighbor = clamp(pixel + ivec2(x, y), ivec2(0), last);
            if (any(notEqual(texelFetch(pickIds, neighbor, 0).rgb, vec3(0))))
            {
                color = outline.color;
                return;
            }
        }
    }
    discard;
}
