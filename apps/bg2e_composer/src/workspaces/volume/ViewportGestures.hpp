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

#include <bg2e/geobuild/OperandPicking.hpp>

#include <utility>

namespace bg2e_composer::workspaces::volume {

class ViewportGesture {
  public:
    enum class Event { Ignore, StartNavigation, MoveNavigation, EndNavigation, Click, Hover };

    Event press(int button, glm::ivec2 position)
    {
        if (active() || button < 0 || button > 2)
        {
            return Event::Ignore;
        }
        _button = button;
        _origin = position;
        _navigation = button != 0;
        return _navigation ? Event::StartNavigation : Event::Ignore;
    }

    Event move(glm::ivec2 position)
    {
        if (!active())
        {
            return Event::Hover;
        }
        if (_navigation)
        {
            return Event::MoveNavigation;
        }
        // Scene's existing click check uses the same pixel on press/release.
        if (position == _origin)
        {
            return Event::Ignore;
        }
        _navigation = true;
        return Event::StartNavigation;
    }

    Event release(int button, glm::ivec2 position)
    {
        if (!active() || button != _button)
        {
            return Event::Ignore;
        }
        const auto result = _navigation ? Event::EndNavigation :
            position == _origin ? Event::Click : Event::Ignore;
        cancel();
        return result;
    }

    bool active() const { return _button >= 0; }
    int button() const { return _button; }
    glm::ivec2 origin() const { return _origin; }

    void cancel()
    {
        _button = -1;
        _navigation = false;
    }

  private:
    int _button = -1;
    bool _navigation = false;
    glm::ivec2 _origin{0};
};

inline bool sameViewport(
    const bg2e::geobuild::ViewportRayInput& a, const bg2e::geobuild::ViewportRayInput& b)
{
    return a.cursor == b.cursor && a.viewportOrigin == b.viewportOrigin && a.viewportSize == b.viewportSize &&
        a.view == b.view && a.projection == b.projection && a.builderToWorld == b.builderToWorld &&
        a.depth == b.depth && a.clipY == b.clipY;
}

class OperandCycle {
  public:
    std::optional<bg2e::geobuild::PrimitiveId> click(
        const bg2e::geobuild::ViewportRayInput& input, const bg2e::geobuild::OperandPick& pick)
    {
        std::vector<bg2e::geobuild::PrimitiveId> candidates;
        candidates.reserve(pick.hits.size());
        for (const auto& hit : pick.hits)
        {
            candidates.push_back(hit.id);
        }
        if (candidates.empty())
        {
            clear();
            return std::nullopt;
        }
        if (_cursor && sameViewport(*_cursor, input) && _revision.lock() == pick.revision && _ids == candidates)
        {
            _index = (_index + 1) % candidates.size();
        }
        else
        {
            _cursor = input;
            _revision = pick.revision;
            _ids = std::move(candidates);
            _index = 0;
        }
        return _ids[_index];
    }

    void clear()
    {
        _cursor.reset();
        _revision.reset();
        _ids.clear();
        _index = 0;
    }

  private:
    std::optional<bg2e::geobuild::ViewportRayInput> _cursor;
    std::weak_ptr<const bg2e::geobuild::OperandRevision> _revision;
    std::vector<bg2e::geobuild::PrimitiveId> _ids;
    std::size_t _index = 0;
};

}
