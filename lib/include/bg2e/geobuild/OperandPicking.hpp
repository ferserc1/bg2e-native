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
#include <bg2e/geobuild/ViewportRay.hpp>

#include <memory>

namespace bg2e::geobuild {

struct OperandPreview {
    PrimitiveId id;
    std::vector<glm::dvec3> positions;
    std::vector<std::uint64_t> indices;
    glm::dvec3 boundsMin;
    glm::dvec3 boundsMax;
};

class BG2E_API OperandRevision {
  public:
    // Prepares the exact triangulations for both preview and picking.
    // Throws if the stored tessellation exceeds the supported index range.
    explicit OperandRevision(Recipe recipe);

    const Recipe& recipe() const;
    const std::vector<OperandPreview>& previews() const;

  private:
    Recipe _recipe;
    std::vector<OperandPreview> _previews;
};

struct OperandHit {
    PrimitiveId id;
    double distance;
};

struct OperandPick {
    std::shared_ptr<const OperandRevision> revision;
    std::vector<OperandHit> hits;
};

// Distances are in world units from the near-plane origin. Supply the limit
// only for external scene occluders. Hits at the limit are included.
// Invalid input returns nullopt, and a valid miss returns an empty hit list.
BG2E_API std::optional<OperandPick> pickOperands(std::shared_ptr<const OperandRevision> revision,
    const ViewportRayInput& input, std::optional<double> maxSceneDistance = std::nullopt);

}
