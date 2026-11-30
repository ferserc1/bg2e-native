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

#include <bg2e/geobuild/Groups.hpp>

#include <unordered_set>

namespace bg2e_composer::workspaces::volume {

inline void removeUnusedMaterials(bg2e::geobuild::SurfaceGroups& groups)
{
    using bg2e::geobuild::GroupId;
    std::unordered_set<GroupId> used;
    for (const auto material : groups.assignments())
    {
        if (material)
        {
            used.insert(*material);
        }
    }

    std::vector<GroupId> unused;
    for (const auto& material : groups.groups())
    {
        if (!used.contains(material.id))
        {
            unused.push_back(material.id);
        }
    }
    for (const auto id : unused)
    {
        groups.removeGroup(id);
    }
}

}
