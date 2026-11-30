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

#include <bg2e/geobuild/PrimitiveDimensions.hpp>
#include <bg2e/geobuild/ViewportRay.hpp>

namespace bg2e_composer::workspaces::volume {

glm::mat4 operandProxyFrame(const glm::mat4& operand, const glm::mat4& builderWorld);

// Transfer the rigid proxy motion to the original affine operand.
glm::mat4 applyOperandProxyMotion(const glm::mat4& operand, const glm::dmat4& worldToBuilder,
    const glm::mat4& builderWorld, const glm::mat4& fromProxy, const glm::mat4& toProxy);

std::optional<glm::mat4> dimensionMarkerFrame(const bg2e::geobuild::DimensionAnchor& anchor,
    const glm::dmat4& view, const glm::dmat4& projection);

std::optional<double> dimensionAxisParameter(const bg2e::geobuild::DimensionAnchor& anchor,
    const bg2e::geobuild::ViewportRay& ray);

}
