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

#include <bg2e/common.hpp>
#include <bg2e/math/glm.hpp>

#include <optional>

namespace bg2e::geobuild {

enum class ClipDepth { Forward, Reversed };
enum class ClipY { Up, Down };

struct ViewportRayInput {
    // Continuous logical coordinates from the top-left of the containing area.
    // For integer pixel indices, use their centers (index + 0.5).
    glm::dvec2 cursor{0.0};
    glm::dvec2 viewportOrigin{0.0};
    glm::dvec2 viewportSize{0.0};
    glm::dmat4 view{1.0};
    glm::dmat4 projection{1.0};
    glm::dmat4 builderToWorld{1.0};
    ClipDepth depth = ClipDepth::Forward;
    ClipY clipY = ClipY::Up;
};

struct ViewportRay {
    glm::dvec3 worldOrigin;
    glm::dvec3 worldDirection;
    glm::dvec3 localOrigin;
    glm::dvec3 localDirection;
    // Both rays use origin + t * direction with t in world units from the
    // near plane. Only the world direction has unit length.
};

BG2E_API std::optional<ViewportRay> buildViewportRay(const ViewportRayInput& input);

}
