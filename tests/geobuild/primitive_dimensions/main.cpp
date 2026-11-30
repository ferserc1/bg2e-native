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

#include <cmath>
#include <limits>
#include <source_location>
#include <stdexcept>

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;

void require(bool condition, std::source_location location = std::source_location::current())
{
    if (!condition)
    {
        throw std::runtime_error("Primitive dimension contract failed at line " + std::to_string(location.line()));
    }
}

glm::dvec3 point(const glm::dmat4& matrix, const glm::dvec3& local)
{
    return glm::dvec3(matrix * glm::dvec4(local, 1.0));
}

void checkResize(const Primitive& primitive, DimensionHandle handle, const glm::dmat4& parent,
    const glm::mat4& output, double expectedExtent)
{
    const auto baseline = parent * glm::dmat4(primitive.localTransform);
    const auto world = parent * glm::dmat4(output);
    const auto index = static_cast<int>(handle);
    const auto axis = index / 2;
    const double side = index % 2 == 0 ? -1.0 : 1.0;
    require(std::abs(glm::length(glm::dvec3(world[axis])) - expectedExtent) < 3e-7);
    require(glm::determinant(glm::dmat3(world)) * glm::determinant(glm::dmat3(baseline)) > 0.0);
    for (int i = 0; i < 3; ++i)
    {
        if (i != axis)
        {
            require(output[i] == primitive.localTransform[i]);
        }
    }
    // Test the full opposite plane, including off-axis samples under shear.
    for (glm::dvec3 sample : {glm::dvec3(0), glm::dvec3(0.5), glm::dvec3(-0.5, 0.25, -0.3)})
    {
        sample[axis] = -0.5 * side;
        require(glm::length(point(world, sample) - point(baseline, sample)) < 3e-7);
    }
}

void checkDoorway()
{
    Primitive door;
    door.localTransform = glm::rotate(glm::mat4(1), glm::radians(33.0f), glm::vec3(0, 1, 0));
    door.localTransform[0] *= 0.73f;
    door.localTransform[1][0] += 0.12f;
    door.localTransform[3] = {0.25f, 1.0f, 0.1f, 1.0f};
    const auto parent = glm::scale(glm::dmat4(1), glm::dvec3(1.6, 0.75, 0.6));
    const auto side = DimensionHandle::PositiveX;
    auto gesture = DimensionGesture::begin(door, side, parent, {true, math::LinearSnapMode::Relative, 0.05}).value();
    const auto exact = gesture.setExtent(0.9).value();
    checkResize(door, side, parent, exact, 0.9);
    const auto originalExtent = gesture.anchor().extent;
    checkResize(door, side, parent, gesture.drag(0.173).value(), originalExtent + 0.15);
    const auto repeated = gesture.drag(-0.12).value();
    checkResize(door, side, parent, repeated, originalExtent - 0.1);
    require(gesture.drag(-0.12).value() == repeated && gesture.drag(0).value() == door.localTransform);
    require(door.localTransform != exact);
    require(!gesture.setExtent(0) && !gesture.setExtent(-1));
    require(!gesture.drag(std::numeric_limits<double>::infinity()));

    door.localTransform = exact;
    const auto restarted = DimensionGesture::begin(door, side, parent, {}).value();
    checkResize(door, side, parent, restarted.drag(0.1).value(), 1.0);
    require(glm::length(restarted.anchor().oppositeCenter - gesture.anchor().oppositeCenter) < 3e-7);
}

void checkCurvesAndReflection()
{
    for (const auto kind : {PrimitiveKind::Cylinder, PrimitiveKind::Sphere})
    {
        Primitive primitive{.kind = kind};
        primitive.localTransform[0] = {-0.8f, 0, 0, 0};
        primitive.localTransform[1] = {0.3f, 2.0f, 0, 0};
        primitive.localTransform[2] = {0.1f, 0, 0.4f, 0};
        const glm::dmat4 parent(1);
        for (const auto handle : {DimensionHandle::NegativeX, DimensionHandle::PositiveY, DimensionHandle::PositiveZ})
        {
            const auto gesture = DimensionGesture::begin(primitive, handle, parent, {}).value();
            checkResize(primitive, handle, parent, gesture.setExtent(1.3).value(), 1.3);
            const auto clamped = gesture.drag(-100).value();
            checkResize(primitive, handle, parent, clamped, DimensionGesture::minimumDragExtent);
            require(glm::length(glm::dvec3(clamped[static_cast<int>(handle) / 2])) > 0.0);
        }
    }
}

void checkAbsolute()
{
    Primitive primitive;
    primitive.localTransform[3].x = 0.023f;
    const glm::dmat4 parent(1);
    const math::LinearSnapSettings snap{true, math::LinearSnapMode::Absolute, 0.05};
    const auto side = DimensionHandle::NegativeX;
    const auto gesture = DimensionGesture::begin(primitive, side, parent, snap).value();
    const auto moved = gesture.drag(0.102).value();
    require(std::abs(point(glm::dmat4(moved), {-0.5, 0, 0}).x + 0.6) < 1e-7);
    checkResize(primitive, side, parent, moved, 1.0 + gesture.anchor().movingCenter.x + 0.6);
    require(gesture.drag(0).value() == primitive.localTransform);

    primitive.localTransform[0][1] = 0.1f;
    const auto tilted = DimensionGesture::begin(primitive, side, parent, snap).value();
    checkResize(primitive, side, parent, tilted.drag(0.102).value(), tilted.anchor().extent + 0.102);
    require(!DimensionGesture::begin(primitive, side, glm::dmat4(0.0), snap));
    require(!DimensionGesture::begin(primitive, static_cast<DimensionHandle>(19), parent, snap));
}

}

int main()
{
    checkDoorway();
    checkCurvesAndReflection();
    checkAbsolute();
}
