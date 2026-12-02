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
// Filters only linear indirect GI using geometric guides, without receiver
// albedo. The atlas variant also isolates UV charts.

    // Position is in world units for camera and in local texel footprints for UV.
    const float PHI_NORMAL = 0.1;
#if ATROUS_ATLAS
    const float PHI_POSITION = 0.5;
#else
    const float PHI_POSITION = 0.05;
#endif
    const float PHI_RADIANCE = 0.8;
    const float kernelWeights[5] = ATROUS_KERNEL_VALUES;

    I2 extent = I2(data.extent.zw);
    if (pixel.x >= extent.x || pixel.y >= extent.y)
    {
        return;
    }
    F4 center = READ_SIGNAL(pixel);
    if (center.a <= 0.5 || !atrousFinite(center.a) || !atrousFinite3(center.rgb))
    {
        WRITE_SIGNAL(center);
        return;
    }

#if ATROUS_ATLAS
    uint chart = READ_CHART(pixel);
    F3 centerPosition = READ_POSITION(pixel);
    F3 centerNormal = READ_NORMAL(pixel);
    if (chart == 0u || !atrousFinite3(centerPosition))
    {
        WRITE_SIGNAL(center);
        return;
    }
    float footprint = 1e30;
    for (int axis = 0; axis < 4; ++axis)
    {
        I2 offset = axis < 2 ? I2(2*axis-1,0) : I2(0,2*axis-5);
        I2 q = pixel+offset;
        if (q.x >= 0 && q.y >= 0 && q.x < extent.x && q.y < extent.y && READ_CHART(q) == chart)
        {
            F3 delta = READ_POSITION(q)-centerPosition;
            float distance = length(delta);
            if (atrousFinite(distance) && distance > 0.0)
            {
                footprint = min(footprint,distance);
            }
        }
    }
    if (footprint == 1e30)
    {
        WRITE_SIGNAL(center);
        return;
    }
#else
    I2 receiver = giReceiverPixel(pixel,data.extent.zw,data.extent.xy);
    float centerDepth = READ_DEPTH(receiver);
    F4 centerWorld = cameraWorldHomogeneous(receiver,data.extent.xy,centerDepth,data.inverseViewProjection);
    F3 centerNormal = READ_NORMAL(receiver)*2.0-1.0;
    if (!atrousFinite(centerDepth) || centerDepth < 0.0 || centerDepth >= 1.0 ||
        !atrousFinite(centerWorld.w) || abs(centerWorld.w) <= 1e-8)
    {
        WRITE_SIGNAL(center);
        return;
    }
    F3 centerPosition = centerWorld.xyz/centerWorld.w;
    float footprint = 1.0;
#endif
    if (!atrousFinite3(centerPosition) || !atrousFinite3(centerNormal) || dot(centerNormal,centerNormal) <= 1e-8)
    {
        WRITE_SIGNAL(center);
        return;
    }
    centerNormal = normalize(centerNormal);
    int stepWidth = int(data.parameters.x);
    float centerWeight = kernelWeights[2]*kernelWeights[2];
    F3 sum = center.rgb*centerWeight;
    float weightSum = centerWeight;
    for (int y = -2; y <= 2; ++y)
    {
        for (int x = -2; x <= 2; ++x)
        {
            I2 q = pixel+I2(x,y)*stepWidth;
            if ((x == 0 && y == 0) || q.x < 0 || q.y < 0 || q.x >= extent.x || q.y >= extent.y)
            {
                continue;
            }
            F4 value = READ_SIGNAL(q);
            if (value.a <= 0.5 || !atrousFinite(value.a) || !atrousFinite3(value.rgb))
            {
                continue;
            }
#if ATROUS_ATLAS
            if (READ_CHART(q) != chart)
            {
                continue;
            }
            F3 normal = READ_NORMAL(q);
            F3 position = READ_POSITION(q);
#else
            I2 guide = giReceiverPixel(q,data.extent.zw,data.extent.xy);
            float depth = READ_DEPTH(guide);
            F4 world = cameraWorldHomogeneous(guide,data.extent.xy,depth,data.inverseViewProjection);
            if (!atrousFinite(depth) || depth < 0.0 || depth >= 1.0 ||
                !atrousFinite(world.w) || abs(world.w) <= 1e-8)
            {
                continue;
            }
            F3 normal = READ_NORMAL(guide)*2.0-1.0;
            F3 position = world.xyz/world.w;
#endif
            if (!atrousFinite3(position) || !atrousFinite3(normal) || dot(normal,normal) <= 1e-8)
            {
                continue;
            }
            normal = normalize(normal);
            F3 delta = position-centerPosition;
            float cosine = clamp(dot(normal,centerNormal),-1.0,1.0);
            float separation = max(abs(dot(delta,normal)),abs(dot(delta,centerNormal)));
#if ATROUS_ATLAS
            if (cosine < 0.9 || length(delta) > footprint*6.0*float(stepWidth) ||
                separation > footprint*0.5)
            {
                continue;
            }
#endif
            // Compare RGB in linear HDR, scaled to the local signal magnitude.
            F3 magnitude = max(abs(value.rgb),abs(center.rgb));
            float radianceScale = max(0.25,max(magnitude.x,max(magnitude.y,magnitude.z)));
            F3 radianceDelta = (value.rgb-center.rgb)/radianceScale;
            float positionDistance = separation/(PHI_POSITION*footprint);
            float weight = kernelWeights[x+2]*kernelWeights[y+2]*
                exp(-(1.0-cosine)/PHI_NORMAL-positionDistance*positionDistance-
                    dot(radianceDelta,radianceDelta)/PHI_RADIANCE);
            sum += weight*value.rgb;
            weightSum += weight;
        }
    }
    WRITE_SIGNAL(F4(sum/weightSum,center.a));
