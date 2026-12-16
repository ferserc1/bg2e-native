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
#include <bg2e/ui/ComponentInspector.hpp>
#include <functional>
#include <utility>
#include <vector>

namespace bg2e {
namespace scene {
class Node;
}
namespace ui {

class BG2E_API NodeEditor {
  public:
    using ChangedCallback = std::function<void()>;

    void setNode(scene::Node* node);
    void setNodes(const std::vector<scene::Node*>& nodes);
    scene::Node* node() const
    {
        return _node;
    }

    // A single selection exposes its read-only runtime UUID for copying.
    void draw();

    void onChanged(ChangedCallback cb)
    {
        _onChanged = cb;
        _componentInspector.onChanged([this]()
                                      {
                                          notifyChanged();
                                      });
    }

    void onResourceChanged(ComponentInspector::ResourceChangedCallback cb)
    {
        _componentInspector.onResourceChanged(std::move(cb));
    }

  protected:
    scene::Node* _node = nullptr;
    size_t _selectionCount = 0;

    ComponentInspector _componentInspector;

    ChangedCallback _onChanged;
    void notifyChanged() const;
};

}
}
