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

#include <bg2e/geobuild/PrimitiveDimensions.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace bg2e::geobuild {

namespace {

bool finiteAffine(const glm::dmat4& matrix)
{
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
        {
            if (!std::isfinite(matrix[column][row]))
            {
                return false;
            }
        }
    }
    const auto determinant = glm::determinant(glm::dmat3(matrix));
    return matrix[0][3] == 0.0 && matrix[1][3] == 0.0 && matrix[2][3] == 0.0 &&
        matrix[3][3] == 1.0 && std::isfinite(determinant) && determinant != 0.0;
}

int alignedWorldAxis(const glm::dvec3& direction)
{
    constexpr double tolerance = 1e-6;
    for (int axis = 0; axis < 3; ++axis)
    {
        if (std::hypot(direction[(axis + 1) % 3], direction[(axis + 2) % 3]) <= tolerance)
        {
            return axis;
        }
    }
    return -1;
}

bool withinMagnitude(glm::dvec3 value, double limit)
{
    return glm::all(glm::lessThanEqual(glm::abs(value), glm::dvec3(limit)));
}

}

DimensionGesture::DimensionGesture(glm::mat4 baseline, DimensionAnchor anchor, glm::dvec3 localOutward,
    int dimensionAxis, int gridAxis, math::LinearSnapSettings snapping)
    : _baseline(baseline), _anchor(anchor), _localOutward(localOutward),
      _dimensionAxis(dimensionAxis), _gridAxis(gridAxis), _snap(snapping)
{
}

std::optional<DimensionGesture> DimensionGesture::begin(const Primitive& primitive, DimensionHandle handle,
    const glm::dmat4& builderToWorld, math::LinearSnapSettings snapping)
{
    const auto index = static_cast<int>(handle);
    const glm::dmat4 local(primitive.localTransform);
    if (index < 0 || index > static_cast<int>(DimensionHandle::PositiveZ) ||
        (primitive.kind != PrimitiveKind::Cube && primitive.kind != PrimitiveKind::Cylinder &&
            primitive.kind != PrimitiveKind::Sphere) ||
        !finiteAffine(local) || !finiteAffine(builderToWorld))
    {
        return std::nullopt;
    }

    const int axis = index / 2;
    const double sign = index % 2 == 0 ? -1.0 : 1.0;
    const auto world = builderToWorld * local;
    if (!finiteAffine(world))
    {
        return std::nullopt;
    }
    const auto axisWorld = glm::dvec3(world[axis]);
    const auto extent = std::hypot(axisWorld.x, axisWorld.y, axisWorld.z);
    if (!std::isfinite(extent) || extent <= 0.0)
    {
        return std::nullopt;
    }

    const auto center = glm::dvec3(world[3]);
    const auto halfAxis = sign * 0.5 * axisWorld;
    const auto outward = sign * axisWorld / extent;
    const auto localOutward = glm::inverse(glm::dmat3(builderToWorld)) * outward;
    const DimensionAnchor anchor{center + halfAxis, center - halfAxis, outward, extent};
    constexpr auto maxDouble = std::numeric_limits<double>::max();
    if (!withinMagnitude(anchor.movingCenter, maxDouble) || !withinMagnitude(anchor.oppositeCenter, maxDouble) ||
        !withinMagnitude(localOutward, maxDouble))
    {
        return std::nullopt;
    }
    return DimensionGesture(primitive.localTransform, anchor,
        localOutward, axis, snapping.mode == math::LinearSnapMode::Absolute ? alignedWorldAxis(outward) : -1, snapping);
}

const DimensionAnchor& DimensionGesture::anchor() const
{
    return _anchor;
}

std::optional<glm::mat4> DimensionGesture::drag(double outwardDisplacement) const
{
    if (!std::isfinite(outwardDisplacement))
    {
        return std::nullopt;
    }
    if (outwardDisplacement == 0.0 && _anchor.extent >= minimumDragExtent)
    {
        return _baseline;
    }

    const bool aligned = _gridAxis >= 0;
    const double component = aligned ? _anchor.outwardDirection[_gridAxis] : 1.0;
    const double start = aligned ? _anchor.movingCenter[_gridAxis] : 0.0;
    const double displacement = _snap.displacement(start, outwardDisplacement * component, aligned) / component;
    return setExtent(std::max(minimumDragExtent, _anchor.extent + displacement));
}

std::optional<glm::mat4> DimensionGesture::setExtent(double extent) const
{
    if (!std::isfinite(extent) || extent <= 0.0)
    {
        return std::nullopt;
    }
    if (extent == _anchor.extent)
    {
        return _baseline;
    }

    const auto axis = glm::dvec3(_baseline[_dimensionAxis]) * (extent / _anchor.extent);
    const auto center = glm::dvec3(_baseline[3]) + _localOutward * (0.5 * (extent - _anchor.extent));
    constexpr auto maxFloat = std::numeric_limits<float>::max();
    if (!withinMagnitude(axis, maxFloat) || !withinMagnitude(center, maxFloat))
    {
        return std::nullopt;
    }

    auto result = _baseline;
    result[_dimensionAxis] = glm::vec4(glm::vec3(axis), 0.0f);
    result[3] = glm::vec4(glm::vec3(center), 1.0f);
    if (!finiteAffine(glm::dmat4(result)))
    {
        return std::nullopt;
    }
    return result;
}

}
