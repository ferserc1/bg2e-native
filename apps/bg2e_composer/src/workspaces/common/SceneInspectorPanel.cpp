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

#include "SceneInspectorPanel.hpp"
#include "../../AppDelegate.hpp"

#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/ui/Layout.hpp>
#include <bg2e/ui/Text.hpp>

namespace bg2e_composer::workspaces::common {

void SceneInspectorPanel::draw(const std::shared_ptr<AppDelegate>& delegate,
    const std::function<void(bg2e::scene::Node*)>& editor)
{
    using namespace bg2e;
    const auto* document = delegate->document();
    const auto selection = delegate->selection();
    if (!document || !document->root || !selection)
    {
        return;
    }
    const auto weak = std::weak_ptr(delegate);
    tree.setReadOnly(!editor);
    components.setReadOnly(!editor);
    tree.setRootNode(document->root.get());
    tree.setSelectionManager(selection.get());
    tree.onSelect([weak](auto node, bool additive)
    {
        if (auto owner = weak.lock())
        {
            owner->selectTreeNode(node->shared_from_this(), additive);
        }
    });
    if (editor)
    {
        tree.onToggleVisibility([weak](bg2e::scene::Node* node)
        {
            auto owner = weak.lock();
            if (!owner || !owner->canOpenDocument())
            {
                return;
            }
            owner->enqueueCpuValueUpdate(owner->rendererGeneration(), [weak, target = node->weak_from_this()](auto&)
            {
                auto current = weak.lock();
                auto item = target.lock();
                auto stage = current ? current->stage() : nullptr;
                if (item && stage && stage->contains(item.get()))
                {
                    item->setVisible(!item->visible());
                    // Persist the edit without consuming an undo slot or discarding redo.
                    stage->markModified(app::CommandCompatibility::Preserve);
                }
            });
        });
        tree.onReparent([weak](auto node, auto parent)
        {
            if (auto owner = weak.lock())
            {
                owner->reparentNode(node->shared_from_this(), parent->shared_from_this());
            }
        });
    }
    const float treeHeight = ui::Layout::getContentRegionAvailHeight() * 0.5f;
    ui::Layout::beginChild("scene_tree", 0.0f, treeHeight);
    const auto reveal = delegate->takeTreeReveal();
    tree.draw(reveal.get());
    ui::Layout::endChild();
    auto* target = selection->selectedNode();
    // Give each inspector its own scroll position, starting at the node name.
    const bool single = target && selection->selectedNodes().size() == 1;
    ui::Layout::beginChild(single ? "node_editor##" + target->identifier() : "node_editor");
    if (selection->selectedNodes().size() > 1)
    {
        ui::Text::text(editor ? "<multiple_selection>" : "Select one node to inspect its branch.");
        ui::Layout::endChild();
        return;
    }
    if (!target)
    {
        ui::Text::text("No selection");
        ui::Layout::endChild();
        return;
    }
    if (editor)
    {
        editor(target);
    }
    else
    {
        ui::Text::text(target->enabled() ? "Enabled" : "Disabled");
        if (target->camera() && delegate->stage()->camera() == target->camera())
        {
            ui::Text::text("Main camera");
        }
        if (auto* scene = target->scene(); scene && target->getComponent<bg2e::scene::PlayerControllerComponent>())
        {
            const auto* player = scene->mainPlayer();
            if (player && player->ownerNode() == target)
            {
                ui::Text::text("Main player");
            }
        }
        components.setNode(target);
        components.setValidationRoot(document->root);
        components.draw();
    }
    ui::Layout::endChild();
}

}
