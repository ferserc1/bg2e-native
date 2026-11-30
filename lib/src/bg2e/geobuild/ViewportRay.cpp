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

#include <bg2e/geobuild/ViewportRay.hpp>

#include <cmath>

namespace bg2e::geobuild {

namespace {

template <glm::length_t Length>
bool finite(const glm::vec<Length, double>& vector)
{
    for (glm::length_t i = 0; i < Length; ++i)
    {
        if (!std::isfinite(vector[i]))
        {
            return false;
        }
    }
    return true;
}

std::optional<glm::dmat4> invert(const glm::dmat4& matrix)
{
    for (int column = 0; column < 4; ++column)
    {
        if (!finite(matrix[column]))
        {
            return std::nullopt;
        }
    }
    const auto determinant = glm::determinant(matrix);
    if (!std::isfinite(determinant) || determinant == 0.0)
    {
        return std::nullopt;
    }
    return glm::inverse(matrix);
}

std::optional<glm::dvec3> unproject(const glm::dmat4& clipToWorld, glm::dvec2 xy, double depth)
{
    const auto homogeneous = clipToWorld * glm::dvec4(xy, depth, 1.0);
    if (!finite(homogeneous) || homogeneous.w == 0.0)
    {
        return std::nullopt;
    }
    const auto point = glm::dvec3(homogeneous) / homogeneous.w;
    return finite(point) ? std::optional{point} : std::nullopt;
}

}

std::optional<ViewportRay> buildViewportRay(const ViewportRayInput& input)
{
    const auto cursor = input.cursor - input.viewportOrigin;
    const auto size = input.viewportSize;
    if (!finite(cursor) || !finite(size) || size.x <= 0.0 || size.y <= 0.0 ||
        cursor.x < 0.0 || cursor.y < 0.0 || cursor.x >= size.x || cursor.y >= size.y)
    {
        return std::nullopt;
    }

    const auto& model = input.builderToWorld;
    if (model[0][3] != 0.0 || model[1][3] != 0.0 || model[2][3] != 0.0 || model[3][3] != 1.0)
    {
        return std::nullopt;
    }
    const auto worldToLocal = invert(model);
    const auto clipToWorld = invert(input.projection * input.view);
    if (!worldToLocal || !clipToWorld)
    {
        return std::nullopt;
    }

    auto clipXY = 2.0 * (cursor / size) - 1.0;
    if (input.clipY == ClipY::Up)
    {
        clipXY.y = -clipXY.y;
    }
    const auto nearDepth = input.depth == ClipDepth::Reversed ? 1.0 : 0.0;
    const auto origin = unproject(*clipToWorld, clipXY, nearDepth);
    // An interior depth gives the same ray toward the far plane and avoids
    // dividing by a near-zero homogeneous w for infinite projections.
    const auto sample = unproject(*clipToWorld, clipXY, 0.5);
    if (!origin || !sample)
    {
        return std::nullopt;
    }

    const auto delta = *sample - *origin;
    const auto length = std::hypot(delta.x, delta.y, delta.z);
    if (!std::isfinite(length) || length == 0.0)
    {
        return std::nullopt;
    }
    const auto direction = delta / length;
    const auto localOrigin = glm::dvec3(*worldToLocal * glm::dvec4(*origin, 1.0));
    const auto localDirection = glm::dvec3(*worldToLocal * glm::dvec4(direction, 0.0));
    if (!finite(localOrigin) || !finite(localDirection) || localDirection == glm::dvec3(0.0))
    {
        return std::nullopt;
    }
    return ViewportRay{*origin, direction, localOrigin, localDirection};
}

}
