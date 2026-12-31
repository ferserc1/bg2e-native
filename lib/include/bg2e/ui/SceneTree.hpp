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

#include <functional>
#include <span>
#include <utility>

namespace bg2e {
namespace scene {
class Node;
}
namespace manipulation {
class SelectionManager;
}
namespace ui {

// SceneTree renders the node hierarchy. Selection is fully delegated to a
// SelectionManager (the single source of truth). When no SelectionManager is
// set, clicks do not change selection and no row is highlighted.
// Hierarchy editing is controlled independently by setReadOnly().
class BG2E_API SceneTree {
  public:
    void setRootNode(scene::Node* root)
    {
        _root = root;
    }
    scene::Node* rootNode() const
    {
        return _root;
    }

    void setSelectionManager(manipulation::SelectionManager* selectionManager)
    {
        _selectionManager = selectionManager;
    }
    manipulation::SelectionManager* selectionManager() const
    {
        return _selectionManager;
    }

    // Keep selection and disclosure available, but suppress hierarchy drag and drop.
    void setReadOnly(bool readOnly)
    {
        _readOnly = readOnly;
    }

    // Optional intent callbacks let applications queue edits at a stopped boundary.
    // With callbacks absent, production immediate behavior is preserved.
    using SelectCallback = std::function<void(scene::Node*, bool)>;
    using ReparentCallback = std::function<void(scene::Node*, scene::Node*)>;
    // Optional editor control, independent of row selection and drag and drop.
    using VisibilityCallback = std::function<void(scene::Node*)>;
    void onToggleVisibility(VisibilityCallback callback)
    {
        _onToggleVisibility = std::move(callback);
    }
    void onSelect(SelectCallback callback)
    {
        _onSelect = std::move(callback);
    }
    void onReparent(ReparentCallback callback)
    {
        _onReparent = std::move(callback);
    }

    void draw();
    // Open ancestors and scroll the requested row into view on this draw.
    void draw(scene::Node* reveal);

    // Called after a drag & drop reparent operation modifies the hierarchy.
    using ChangedCallback = std::function<void()>;
    void onChanged(ChangedCallback cb)
    {
        _onChanged = std::move(cb);
    }

  protected:
    scene::Node* _root = nullptr;
    manipulation::SelectionManager* _selectionManager = nullptr;

    ChangedCallback _onChanged;
    SelectCallback _onSelect;
    ReparentCallback _onReparent;

    void drawNode(scene::Node* node);
    void handleClick(scene::Node* node);
    void handleDragSource(scene::Node* node);
    void handleDropTarget(scene::Node* target);
    void reparentNode(scene::Node* node, scene::Node* newParent);
    void notifyChanged() const;

    static bool isAncestor(scene::Node* ancestor, scene::Node* node);

  private:
    bool _readOnly = false;
    VisibilityCallback _onToggleVisibility;

    void drawNode(scene::Node* node, std::span<scene::Node* const> revealPath);
};

}
}
