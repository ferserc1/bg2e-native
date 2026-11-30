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

#include <bg2e/geobuild/Recipe.hpp>
#include <bg2e/math/linear_snapping.hpp>

namespace bg2e::geobuild {

// Y handles are the cylinder caps. Its X and Z handles and all sphere
// handles are on the canonical bounding box.
enum class DimensionHandle { NegativeX, PositiveX, NegativeY, PositiveY, NegativeZ, PositiveZ };

struct DimensionAnchor {
    glm::dvec3 movingCenter;
    glm::dvec3 oppositeCenter;
    glm::dvec3 outwardDirection;
    double extent;
};

class BG2E_API DimensionGesture {
  public:
    static constexpr double minimumDragExtent = 0.000001;

    static std::optional<DimensionGesture> begin(const Primitive& primitive, DimensionHandle handle,
        const glm::dmat4& builderToWorld, math::LinearSnapSettings snapping);

    const DimensionAnchor& anchor() const;
    // Signed world displacement from the captured handle, positive outward.
    // Samples never mutate the recipe. Discard the result to cancel.
    std::optional<glm::mat4> drag(double outwardDisplacement) const;
    // Exact positive world dimension, subject to recipe matrix precision.
    std::optional<glm::mat4> setExtent(double extent) const;

  private:
    DimensionGesture(glm::mat4 baseline, DimensionAnchor anchor, glm::dvec3 localOutward,
        int dimensionAxis, int gridAxis, math::LinearSnapSettings snapping);

    glm::mat4 _baseline;
    DimensionAnchor _anchor;
    glm::dvec3 _localOutward;
    int _dimensionAxis;
    int _gridAxis;
    math::LinearSnapGesture _snap;
};

}
