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

#include "OperandManipulation.hpp"

#include <cmath>

namespace bg2e_composer::workspaces::volume {

glm::mat4 operandProxyFrame(const glm::mat4& operand, const glm::mat4& builderWorld)
{
    const glm::dmat4 world = glm::dmat4(builderWorld) * glm::dmat4(operand);
    const auto x = glm::normalize(glm::dvec3(world[0]));
    const auto z = glm::normalize(glm::cross(x, glm::dvec3(world[1])));
    return {glm::vec4(glm::vec3(x), 0), glm::vec4(glm::vec3(glm::cross(z, x)), 0),
        glm::vec4(glm::vec3(z), 0), glm::vec4(world[3])};
}

glm::mat4 applyOperandProxyMotion(const glm::mat4& operand, const glm::dmat4& worldToBuilder,
    const glm::mat4& builderWorld, const glm::mat4& fromProxy, const glm::mat4& toProxy)
{
    auto result = operand;
    if (glm::mat3(fromProxy) != glm::mat3(toProxy))
    {
        const auto worldRotation = glm::dmat3(toProxy) * glm::inverse(glm::dmat3(fromProxy));
        const auto localRotation = glm::dmat3(worldToBuilder) * worldRotation * glm::dmat3(builderWorld);
        for (int column = 0; column < 3; ++column)
        {
            result[column] = glm::vec4(glm::vec3(localRotation * glm::dvec3(operand[column])), 0);
        }
    }
    const auto delta = glm::dvec3(toProxy[3]) - glm::dvec3(fromProxy[3]);
    result[3] += glm::vec4(glm::vec3(glm::dmat3(worldToBuilder) * delta), 0);
    return result;
}

std::optional<glm::mat4> dimensionMarkerFrame(const bg2e::geobuild::DimensionAnchor& anchor,
    const glm::dmat4& view, const glm::dmat4& projection)
{
    const auto clip = projection * view * glm::dvec4(anchor.movingCenter, 1);
    const double edgeLength = 0.030 * clip.w / std::abs(projection[1][1]);
    if (!std::isfinite(edgeLength) || edgeLength <= 0.0)
    {
        return std::nullopt;
    }
    auto frame = glm::scale(glm::mat4(1), glm::vec3(static_cast<float>(edgeLength)));
    frame[3] = glm::vec4(glm::vec3(anchor.movingCenter), 1);
    return frame;
}

std::optional<double> dimensionAxisParameter(const bg2e::geobuild::DimensionAnchor& anchor,
    const bg2e::geobuild::ViewportRay& ray)
{
    const auto& axis = anchor.outwardDirection;
    const auto fromRay = anchor.movingCenter - ray.worldOrigin;
    const double cosine = glm::dot(axis, ray.worldDirection);
    const double denominator = 1.0 - cosine * cosine;
    if (denominator <= 1e-8)
    {
        return std::nullopt;
    }
    const double parameter = (cosine * glm::dot(ray.worldDirection, fromRay) - glm::dot(axis, fromRay)) /
        denominator;
    return std::isfinite(parameter) ? std::optional{parameter} : std::nullopt;
}

}
