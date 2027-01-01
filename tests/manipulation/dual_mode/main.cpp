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

#include <bg2e/manipulation/SelectionManager.hpp>
#include <bg2e/manipulation/SelectableComponent.hpp>
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <bg2e/manipulation/GizmoAndSelectionRenderer.hpp>
#include <bg2e/geo/cube.hpp>
#include <bg2e/scene/ComponentEditing.hpp>
#include <bg2e/scene/UserInterfaceComponent.hpp>
#include <stdexcept>

using namespace bg2e;

void require(bool value)
{
    if (!value)
    {
        throw std::runtime_error("Draw selection check failed");
    }
}

void panelSelection(draw::Engine& engine)
{
    auto node = std::make_shared<scene::Node>();
    auto panel = std::make_shared<scene::UserInterfaceComponent>();
    auto selectable = std::make_shared<manipulation::SelectableComponent>();
    node->addComponent(panel);
    node->addComponent(selectable);
    manipulation::SelectionManager manager(&engine);
    int changes = 0;
    manager.onSelect([&]()
    {
        ++changes;
    });
    require(manager.addToSelectedItems(node.get()));
    const auto item = manager.selectedItem();
    const auto id = selectable->identifier(0);
    const auto checkSelection = [&]()
    {
        manager.refreshSelection();
        require(changes == 1 && manager.selectedItem() == item && manager.selectedNode() == node.get());
        require(item && item->lockRenderable() == panel && selectable->isSelected(0));
        require(id && selectable->identifier(0) == id);
    };
    for (const char* key : {"width", "height"})
    {
        scene::editing::PropertyEdit edit{{{panel->typeName(), key, {}, false}},
            reflection::PropertyType::Float, 0.1f};
        auto transaction = scene::editing::editProperty(panel, edit);
        require(transaction->begin().accepted() && transaction->update(edit).accepted());
        checkSelection();
        edit.proposed = 0.15f;
        require(transaction->update(edit).accepted() && transaction->changed());
        checkSelection();
        require(transaction->undo().accepted());
        checkSelection();
        require(transaction->redo().accepted());
        checkSelection();
    }
    require(panel->width() == 0.15f && panel->height() == 0.15f);
    node->removeComponent(panel);
    node->addComponent(panel->clone());
    manager.refreshSelection();
    require(item->expired() && !manager.selectedNode() && selectable->identifier(0) != id);
}

int main()
{
    // CPU-only contract checks: no Engine::init, window, GPU or MainLoop.
    draw::Engine engine;
    panelSelection(engine);
    manipulation::SelectionManager manager(&engine);
    manager.init();
    auto geometry = std::make_shared<draw::Drawable>();
    geometry->setMesh(geo::createCube(1.0f, 1.0f, 1.0f));
    auto node = std::make_shared<scene::Node>();
    auto drawable = std::make_shared<scene::DrawableComponent>(geometry);
    auto selectable = std::make_shared<manipulation::SelectableComponent>();
    node->addComponent(drawable);
    node->addComponent(selectable);
    int changes = 0;
    manager.onSelect([&changes]()
    {
        ++changes;
    });
    require(manager.addToSelectedItems(node.get(), drawable.get(), 0));
    require(manager.addToSelectedItems(node.get(), drawable.get(), 1));
    require(manager.selectedNodes().size() == 1);
    require(manager.selectedMesh() == geometry.get());
    require(manager.selectedItem()->lockMesh() == geometry);
    require(selectable->isSelected(0) && selectable->isSelected(1));
    bool pickRejected = false;
    try
    {
        manager.pick(node.get(), glm::mat4{1}, glm::mat4{1}, math::Viewport{800, 600}, 0, 0);
    }
    catch (const std::logic_error&)
    {
        pickRejected = true;
    }
    require(pickRejected && manager.selectedItems().size() == 2);
    auto first = manager.selectedItem();
    const auto oldId = selectable->identifier(0);
    require(oldId && changes == 2);
    require(manager.addToSelectedItems(node.get(), drawable.get(), 0));
    require(changes == 2); // Duplicate selection never notifies.

    // Same-owner geometry replacement with the same submesh count expires IDs.
    geometry->setMesh(geo::createCube(1.0f, 1.0f, 1.0f));
    require(first->expired());
    manager.refreshSelection();
    require(manager.selectedItems().empty() && manager.selectedNodes().empty());
    require(changes == 3 && selectable->identifier(0) != oldId);
    require(!selectable->isSelected(0));
    require(!selectable->isSelected(999) && selectable->identifier(999) == 0);

    require(manager.addToSelectedItems(node.get(), drawable.get(), 0));
    auto second = manager.selectedItem();
    node->removeComponent(drawable); // External owners deliberately keep it alive.
    require(second->expired() && !second->lockMesh());
    require(manager.selectedNode() == nullptr);
    manager.refreshSelection();
    require(manager.selectedNodes().empty());

    // CPU serialization retains intent/common attributes, never runtime IDs.
    selectable->setPriority(17);
    auto document = selectable->serializeReferences({});
    manipulation::SelectableComponent restored;
    restored.deserialize(document, {});
    require(restored.priority() == 17 && restored.submeshCount() == 0);
    auto cloned = std::dynamic_pointer_cast<manipulation::SelectableComponent>(selectable->clone());
    require(cloned && cloned->priority() == 17 && cloned->gizmoIdentifier() != selectable->gizmoIdentifier());

    node->addComponent(drawable);
    require(manager.addToSelectedItems(node.get(), drawable.get(), 0));
    auto third = manager.selectedItem();
    node.reset();
    require(third->expired());
    manager.refreshSelection();
    require(!manager.selectedNode());

    auto group = std::make_shared<scene::Node>();
    require(manager.addToSelectedItems(group.get()));
    require(manager.addToSelectedItems(group.get()));
    require(manager.selectedNodes().size() == 1);
    group.reset();
    manager.refreshSelection();
    require(manager.selectedNodes().empty());

    manipulation::GizmoComponent gizmo(&engine);
    auto gizmoClone = std::dynamic_pointer_cast<manipulation::GizmoComponent>(gizmo.clone());
    require(!gizmo.transformDrawable());
    require(gizmoClone && !gizmoClone->drawable() && !gizmoClone->transformDrawable());
    manipulation::GizmoAndSelectionRenderer overlay;
    overlay.init(&engine);
    return 0;
}
