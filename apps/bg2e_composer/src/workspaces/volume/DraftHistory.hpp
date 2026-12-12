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
#include <bg2e/scene/GeometryBuilderComponent.hpp>

#include <utility>

namespace bg2e_composer::workspaces::volume {

struct Draft {
    bg2e::geobuild::Recipe recipe;
    bg2e::geobuild::SavedSurfaceGroups groups;
    std::optional<bg2e::geobuild::PrimitiveId> activeOperand;
    using Builder = bg2e::scene::GeometryBuilderComponent;
    Builder::Destination destination = Builder::Destination::Drawable;
    Builder::Collision collision = Builder::Collision::TriangleMesh;
};

class DraftHistory {
  public:
    explicit DraftHistory(Draft initial) : _states{std::move(initial)}
    {
    }

    const Draft& current() const
    {
        return _states[_cursor];
    }

    void select(std::optional<bg2e::geobuild::PrimitiveId> operand)
    {
        _states[_cursor].activeOperand = operand;
    }

    bool atBaseline() const
    {
        return _cursor == 0;
    }

    bool available(bool redo) const
    {
        return redo ? _cursor + 1 < _states.size() : _cursor != 0;
    }

    bool step(bool redo)
    {
        if (!available(redo))
        {
            return false;
        }
        _cursor = redo ? _cursor + 1 : _cursor - 1;
        return true;
    }

    void record(Draft draft)
    {
        // Reserve before truncating redo so allocation failure keeps history.
        _states.reserve(_cursor + 2);
        _states.resize(_cursor + 1);
        _states.push_back(std::move(draft));
        ++_cursor;
    }

  private:
    std::vector<Draft> _states;
    std::size_t _cursor = 0;
};

}
