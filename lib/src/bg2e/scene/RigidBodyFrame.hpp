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

#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <cmath>

namespace bg2e::scene::detail {

inline const char* affineError(const glm::mat4& matrix)
{
    for (int i = 0; i < 4; ++i)
    {
        for (int j = 0; j < 4; ++j)
        {
            if (!std::isfinite(matrix[i][j]))
            {
                return "Non-finite collision transform";
            }
        }
        if (matrix[i].w != (i == 3 ? 1.0f : 0.0f))
        {
            return "Collision transforms must be affine";
        }
    }
    const auto determinant = glm::determinant(glm::mat3(matrix));
    return std::isfinite(determinant) && determinant != 0 ? nullptr : "Singular collision transform";
}

inline bool invertibleAffine(const glm::mat4& matrix)
{
    return affineError(matrix) == nullptr;
}

inline const char* collisionFrame(const glm::mat4& matrix, RigidBodyComponent::Frame& result)
{
    if (const auto* error = affineError(matrix))
    {
        return error;
    }
    auto scale = TransformComponent::extractScale(matrix);
    if (glm::determinant(glm::mat3(matrix)) < 0)
    {
        scale.x = -scale.x;
    }
    glm::mat3 axes(matrix);
    for (int i = 0; i < 3; ++i)
    {
        if (!std::isfinite(scale[i]) || scale[i] == 0)
        {
            return "Invalid collision scale";
        }
        axes[i] /= scale[i];
    }
    constexpr float tolerance = 1e-5f;
    if (std::abs(glm::dot(axes[0], axes[1])) > tolerance ||
        std::abs(glm::dot(axes[0], axes[2])) > tolerance ||
        std::abs(glm::dot(axes[1], axes[2])) > tolerance)
    {
        return "Rigid bodies and native primitives cannot represent shear";
    }
    result = {{glm::dvec3(matrix[3]), glm::normalize(glm::quat_cast(axes))}, scale};
    return nullptr;
}

inline const char* rigidBodyFrame(Node* node, RigidBodyComponent::Frame& result)
{
    auto* domain = node && node->parent() ? node->parent()->physicsDomain() : nullptr;
    if (!domain || node->getComponent<PhysicsDomainComponent>())
    {
        return "A rigid body must descend from a physics domain and cannot itself be a domain";
    }
    const auto matrix = domain->relativeMatrix(node);
    return collisionFrame(matrix, result);
}

}
