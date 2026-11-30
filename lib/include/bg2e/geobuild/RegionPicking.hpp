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

#include <bg2e/geobuild/Regions.hpp>
#include <bg2e/geobuild/ViewportRay.hpp>

namespace bg2e::geobuild {

struct RegionHit {
    std::shared_ptr<const LogicalRegions> revision;
    RegionId region;
    glm::dvec3 localPosition;
    glm::dvec3 worldPosition;
    double distance;

    bool isCurrent(const LogicalRegions& displayed) const
    {
        return revision.get() == &displayed;
    }
};

// Query the displayed revision. Distance and the optional external occlusion
// limit use world units from the near-plane origin. Invalid inputs and misses
// return nullopt. Shared-edge ties prefer the lower revision-local region ID.
BG2E_API std::optional<RegionHit> pickRegion(std::shared_ptr<const LogicalRegions> revision,
    const ViewportRayInput& input, std::optional<double> maxSceneDistance = std::nullopt);

}
