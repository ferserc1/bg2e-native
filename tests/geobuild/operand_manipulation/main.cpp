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

#include <workspaces/volume/OperandManipulation.hpp>

#include <cmath>
#include <source_location>
#include <stdexcept>

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;
using namespace bg2e_composer::workspaces::volume;

void require(bool condition, std::source_location where = std::source_location::current())
{
    if (!condition)
    {
        throw std::runtime_error("Operand manipulation contract failed at line " + std::to_string(where.line()));
    }
}

void checkProxy()
{
    auto builder = glm::rotate(glm::mat4(1), 0.35f, glm::vec3(0, 0, 1)) *
        glm::scale(glm::mat4(1), glm::vec3(1.5f, 2.0f, 0.75f));
    builder[3] = {2, -3, 1, 1};
    auto operand = glm::scale(glm::mat4(1), glm::vec3(-1, 0.6f, 2));
    operand[1].x = 0.22f;
    operand[3] = {0.1f, 0.3f, 0.7f, 1};
    const auto proxy = operandProxyFrame(operand, builder);
    const auto inverse = glm::inverse(glm::dmat4(builder));
    auto translated = proxy;
    translated[3].x += 0.10f;
    const auto moved = applyOperandProxyMotion(operand, inverse, builder, proxy, translated);
    for (int axis = 0; axis < 3; ++axis)
    {
        require(moved[axis] == operand[axis]);
    }
    require(glm::distance(glm::vec3((builder * moved)[3]), glm::vec3(translated[3])) < 1e-6f);

    const auto rotation = glm::rotate(glm::mat4(1), 0.7f, glm::vec3(0, 1, 0));
    auto rotatedProxy = rotation * proxy;
    rotatedProxy[3] = proxy[3];
    const auto rotated = applyOperandProxyMotion(operand, inverse, builder, proxy, rotatedProxy);
    const auto world = builder * rotated;
    const auto original = builder * operand;
    require(rotated[3] == operand[3]);
    require(glm::determinant(glm::mat3(world)) < 0);
    for (int axis = 0; axis < 3; ++axis)
    {
        require(glm::distance(glm::vec3(world[axis]), glm::vec3(rotation * original[axis])) < 1e-6f);
    }
}

void checkSignedHandles()
{
    Primitive operand;
    operand.localTransform[1].x = 0.4f;
    const auto parent = glm::scale(glm::dmat4(1), glm::dvec3(2, 3, 1));
    for (const auto handle : {DimensionHandle::NegativeX, DimensionHandle::PositiveX})
    {
        const auto gesture = DimensionGesture::begin(operand, handle, parent,
            {true, math::LinearSnapMode::Relative, 0.05}).value();
        const auto& anchor = gesture.anchor();
        const glm::dvec3 direction(0, 0, -1);
        const glm::dvec3 start = anchor.movingCenter + glm::dvec3(0, 0, 4);
        const auto input = ViewportRay{start, direction, {}, {}};
        const auto moved = ViewportRay{start + anchor.outwardDirection * 0.112, direction, {}, {}};
        const auto baseline = dimensionAxisParameter(anchor, input).value();
        const auto edge = dimensionAxisParameter(anchor, moved).value();
        const auto changed = gesture.drag(edge - baseline).value();
        const auto result = DimensionGesture::begin({.localTransform = changed}, handle, parent, {}).value();
        require(std::abs(result.anchor().extent - 2.10) < 1e-6);
        require(glm::distance(result.anchor().oppositeCenter, anchor.oppositeCenter) < 1e-6);
        require(glm::distance(result.anchor().movingCenter, anchor.movingCenter + 0.1 * anchor.outwardDirection) < 1e-6);
        require(gesture.drag(0).value() == operand.localTransform);
        require(!dimensionAxisParameter(anchor, {start, anchor.outwardDirection, {}, {}}));
    }
}

void checkCubeFrames()
{
    const Primitive operand;
    const auto view = glm::lookAt(glm::dvec3(0, 0, 5), glm::dvec3(0), glm::dvec3(0, 1, 0));
    for (const auto& projection : {glm::perspectiveRH_ZO(1.0, 4.0 / 3.0, 0.1, 100.0),
             glm::orthoRH_ZO(-2.0, 2.0, -1.5, 1.5, 0.1, 100.0)})
    {
        for (const auto handle : {DimensionHandle::PositiveZ, DimensionHandle::NegativeZ})
        {
            const auto gesture = DimensionGesture::begin(operand, handle, glm::dmat4(1), {}).value();
            const auto frame = dimensionMarkerFrame(gesture.anchor(), view, projection).value();
            require(glm::dvec3(frame[3]) == gesture.anchor().movingCenter);
            require(frame[0].x > 0.0f && frame[0].x == frame[1].y && frame[1].y == frame[2].z);
        }
    }
}

}

int main()
{
    checkProxy();
    checkSignedHandles();
    checkCubeFrames();
}
