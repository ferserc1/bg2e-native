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

#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace bg2e::geobuild {

enum class SourcePatch {
    NegativeX, PositiveX, NegativeY, PositiveY, NegativeZ, PositiveZ,
    CylinderBottom, CylinderTop, CylinderSide, SphereExterior
};

struct TriangleSource {
    PrimitiveId operandId;
    SourcePatch patch;
};

struct EvaluatedGeometry {
    std::vector<glm::dvec3> positions;
    // Consecutive triples are outward-wound triangles. Shared vertex indices
    // identify topological adjacency, including across source patch boundaries.
    std::vector<std::uint64_t> indices;
    std::vector<TriangleSource> triangleSources;
};

enum class EvaluationErrorCode { InvalidInput, LibraryError };

struct EvaluationError {
    EvaluationErrorCode code;
    PrimitiveId operandId;
    std::string message;
};

// A successful evaluation always holds a non-null immutable geometry snapshot.
// An empty recipe or a boolean that removes all geometry returns empty arrays.
using EvaluationResult = std::variant<std::shared_ptr<const EvaluatedGeometry>, EvaluationError>;

BG2E_API EvaluationResult evaluate(const Recipe& recipe);

}
