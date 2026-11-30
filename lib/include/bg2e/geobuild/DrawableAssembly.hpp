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
#include <bg2e/geobuild/SurfaceVertices.hpp>

#include <map>

namespace bg2e::draw {
class Drawable;
}

namespace bg2e::geobuild {

struct DrawableAssembly {
    // Null for an empty volume. A nonempty Drawable is prepared on the CPU
    // and can be loaded through Drawable::load at the graphics safe boundary.
    std::shared_ptr<draw::Drawable> drawable;
    // Each populated group maps to its ordinary submesh/material slot.
    // The implicit default group is represented by std::nullopt.
    std::map<std::optional<GroupId>, std::uint32_t> groupSlots;
};

// The baked surface and assignments must refer to the same revision.
// Assembling after a group edit changes only index ranges and definitions.
BG2E_API DrawableAssembly assembleDrawable(const SurfaceVertices& surface, const SurfaceGroups& groups);

}
