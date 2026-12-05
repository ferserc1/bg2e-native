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
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(set=0,binding=0) uniform textureCube source;
layout(set=0,binding=1) uniform sampler filterSampler;
layout(push_constant) uniform Params { float width, height, exposure; int face, sdr; uint firstRow; } p;
layout(location=0) out vec4 color;
void main()
{
    vec2 uv = (gl_FragCoord.xy + vec2(0.0, float(p.firstRow))) / vec2(p.width, p.height);
    float longitude = (uv.x - 0.5) * 2.0 * PI;
    float polar = uv.y * PI;
    vec3 direction = p.face >= 0 ? cubeDirection(uint(p.face), uv)
        : vec3(sin(polar)*cos(longitude), cos(polar), sin(polar)*sin(longitude));
    vec3 rgb = textureLod(samplerCube(source, filterSampler), direction, 0.0).rgb;
    if (p.sdr != 0)
    {
        rgb = clamp(rgb * exp2(p.exposure), 0.0, 1.0);
        rgb = mix(1.055 * pow(rgb, vec3(1.0/2.4)) - 0.055, 12.92 * rgb, lessThanEqual(rgb, vec3(0.0031308)));
    }
    color = vec4(rgb, 1.0);
}
