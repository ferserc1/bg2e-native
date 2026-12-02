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

ivec2 giReceiverPixel(ivec2 pixel, uvec2 signalExtent, uvec2 surfaceExtent)
{
    return min(ivec2((vec2(pixel)+0.5)/vec2(signalExtent)*vec2(surfaceExtent)),ivec2(surfaceExtent)-1);
}

vec4 cameraWorldHomogeneous(ivec2 pixel, uvec2 extent, float depth, mat4 inverseViewProjection)
{
    vec2 uv = (vec2(pixel)+0.5)/vec2(extent);
    return inverseViewProjection*vec4(uv.x*2.0-1.0,1.0-uv.y*2.0,depth,1.0);
}
