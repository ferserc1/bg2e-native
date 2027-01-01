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

#include <bg2e/scene/UserInterfaceComponent.hpp>

namespace bg2e::manipulation::detail {

// A panel always exposes the same screen at submesh zero. Resizing replaces
// both render resources, while the component remains the editable target.
struct SelectionIdentity {
    std::shared_ptr<const void> resource;
    std::shared_ptr<const void> mesh;
};

inline SelectionIdentity selectionIdentity(scene::DrawableRenderComponent& component)
{
    if (dynamic_cast<scene::UserInterfaceComponent*>(&component))
    {
        auto panel = component.weak_from_this().lock();
        return {panel, panel};
    }
    return {component.geometryIdentity(), component.geometry()};
}

}
