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

#include <array>
#include <optional>
#include <span>
#include <string>

namespace bg2e::geobuild {

using GroupId = std::uint64_t;

struct SurfaceGroup {
    GroupId id;
    std::string label;
};

using SignaturePoint = std::array<double, 3>;
using SignatureEdge = std::array<SignaturePoint, 2>;
using SignatureTriangle = std::array<SignaturePoint, 3>;

struct RegionReference {
    TriangleSource source;
    std::vector<SignatureEdge> boundary;
    // Present for closed patches and boundaries shared by multiple regions.
    std::vector<SignatureTriangle> triangles;
};

struct SavedGroupAssignment {
    RegionReference region;
    GroupId group;
};

struct SavedSurfaceGroups {
    static constexpr std::uint32_t currentSignatureVersion = 1;
    std::uint32_t signatureVersion = currentSignatureVersion;
    GroupId lastGroupId = 0;
    std::vector<SurfaceGroup> groups;
    std::vector<SavedGroupAssignment> assignments;
};

class BG2E_API SurfaceGroups {
  public:
    explicit SurfaceGroups(std::shared_ptr<const LogicalRegions> revision);

    const LogicalRegions& revision() const;
    const std::vector<SurfaceGroup>& groups() const;
    const std::vector<std::optional<GroupId>>& assignments() const;

    std::optional<GroupId> createGroup(std::string label);
    bool removeGroup(GroupId group);
    // An empty group clears assignments. Rejects stale revisions or invalid
    // IDs atomically, including when only one ID in the batch is invalid.
    bool assign(const LogicalRegions& revision, std::span<const RegionId> regions, std::optional<GroupId> group);

    // Pass the recipe used to evaluate the corresponding revision.
    SavedSurfaceGroups save(const Recipe& recipe) const;
    // Unsupported versions and invalid group catalogs throw std::invalid_argument.
    // Unknown, conflicting or ambiguous assignment references are ignored.
    static SurfaceGroups restore(std::shared_ptr<const LogicalRegions> revision, const Recipe& recipe,
        const SavedSurfaceGroups& saved);

  private:
    std::shared_ptr<const LogicalRegions> _revision;
    GroupId _lastGroupId = 0;
    std::vector<SurfaceGroup> _groups;
    std::vector<std::optional<GroupId>> _assignments;
};

}
