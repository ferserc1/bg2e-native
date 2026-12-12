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

#pragma once

#include "../scene/ColliderTransform.hpp"
#include <bg2e/draw/pipeline/OverlayPass.hpp>
#include <bg2e/scene/Node.hpp>
#include <cmath>
#include <limits>
#include <numbers>

namespace bg2e::manipulation::detail {

struct ColliderBounds {
    glm::vec3 low{std::numeric_limits<float>::max()};
    glm::vec3 high{std::numeric_limits<float>::lowest()};

    bool valid() const
    {
        return glm::all(glm::lessThanEqual(low, high));
    }
};

// Only indexed vertices participate in collision. Retain the local axes even
// when a parent or the collider offset rotates the resulting box.
inline ColliderBounds localBounds(const draw::Drawable::Mesh& mesh, const std::vector<glm::mat4>& transforms)
{
    ColliderBounds bounds;
    if (transforms.size() > mesh.submeshes.size())
    {
        return {};
    }
    for (size_t i = 0; i < transforms.size(); ++i)
    {
        const auto& sub = mesh.submeshes[i];
        if (sub.firstIndex > mesh.indices.size() || sub.indexCount > mesh.indices.size() - sub.firstIndex ||
            sub.indexCount % 3 != 0)
        {
            return {};
        }
        for (size_t j = 0; j < sub.indexCount; ++j)
        {
            const auto index = mesh.indices[sub.firstIndex + j];
            if (index >= mesh.vertices.size())
            {
                return {};
            }
            const glm::vec3 point(transforms[i] * glm::vec4(mesh.vertices[index].position, 1));
            if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
            {
                return {};
            }
            bounds.low = glm::min(bounds.low, point);
            bounds.high = glm::max(bounds.high, point);
        }
    }
    return bounds;
}

template<class Emit>
void colliderEdges(const scene::ColliderComponent::Settings& shape, ColliderBounds bounds, Emit emit)
{
    using Kind = scene::ColliderComponent::Kind;
    if (shape.kind == Kind::Box || shape.kind == Kind::ConvexHull || shape.kind == Kind::TriangleMesh)
    {
        if (shape.kind == Kind::Box)
        {
            bounds = {-0.5f * shape.size, 0.5f * shape.size};
        }
        if (!bounds.valid())
        {
            return;
        }
        glm::vec3 corners[8];
        for (int i = 0; i < 8; ++i)
        {
            corners[i] = {i & 1 ? bounds.high.x : bounds.low.x, i & 2 ? bounds.high.y : bounds.low.y,
                i & 4 ? bounds.high.z : bounds.low.z};
            for (int bit : {1, 2, 4})
            {
                if (i & bit)
                {
                    emit(corners[i ^ bit], corners[i]);
                }
            }
        }
        return;
    }

    const glm::vec3 x(shape.radius, 0, 0), y(0, shape.radius, 0), z(0, 0, shape.radius);
    const auto arc = [&](glm::vec3 center, glm::vec3 u, glm::vec3 v, int steps = 64)
    {
        auto previous = center + u;
        for (int i = 1; i <= steps; ++i)
        {
            const float angle = std::numbers::pi_v<float> * i / 32.0f;
            const auto next = center + u * std::cos(angle) + v * std::sin(angle);
            emit(previous, next);
            previous = next;
        }
    };
    if (shape.kind == Kind::Sphere)
    {
        arc(glm::vec3(0), x, y);
        arc(glm::vec3(0), x, z);
        arc(glm::vec3(0), y, z);
        return;
    }
    const bool capsule = shape.kind == Kind::Capsule;
    const glm::vec3 top(0, shape.height * 0.5f - (capsule ? shape.radius : 0.0f), 0);
    arc(top, x, z);
    if (top.y > 0)
    {
        arc(-top, x, z);
        for (auto side : {x, -x, z, -z})
        {
            emit(side - top, side + top);
        }
    }
    if (capsule)
    {
        for (auto side : {x, z})
        {
            arc(top, side, y, 32);
            arc(-top, side, -y, 32);
        }
    }
}

// Clip before the perspective divide. Expand perpendicular to the segment in
// output pixels, then convert the half-width back to NDC on each axis.
inline void appendStroke(std::vector<draw::pipeline::OverlayStroke>& output, glm::vec4 a, glm::vec4 b,
    glm::vec2 extent, int pixels)
{
    const auto clip = [&](float p, float q)
    {
        if (p < 0 && q < 0)
        {
            return false;
        }
        if (p < 0)
        {
            a = glm::mix(a, b, p / (p - q));
        }
        else if (q < 0)
        {
            b = glm::mix(b, a, q / (q - p));
        }
        return true;
    };
    if (!clip(a.z, b.z) || !clip(a.w - a.z, b.w - b.z) || !(a.w > 0 && b.w > 0))
    {
        return;
    }
    const auto margin = glm::vec2(1) + float(pixels) / extent;
    for (int i = 0; i < 2; ++i)
    {
        if (!clip(margin[i] * a.w + a[i], margin[i] * b.w + b[i]) ||
            !clip(margin[i] * a.w - a[i], margin[i] * b.w - b[i]))
        {
            return;
        }
    }
    const auto start = glm::vec2(a) / a.w;
    const auto end = glm::vec2(b) / b.w;
    const auto delta = (end - start) * extent;
    const auto length = glm::length(delta);
    if (!(length > 1e-5f) || !std::isfinite(length))
    {
        return;
    }
    const auto tangent = delta / length;
    const auto halfWidth = float(pixels) / extent;
    const auto normal = glm::vec2(-tangent.y, tangent.x) * halfWidth;
    // Square caps close joins between adjacent chords.
    const auto cap = tangent * halfWidth;
    output.push_back({glm::vec4(start - cap, end + cap), glm::vec4(normal, 0, 0)});
}

}
