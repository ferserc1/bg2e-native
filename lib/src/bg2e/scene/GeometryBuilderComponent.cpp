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

#include <bg2e/scene/GeometryBuilderComponent.hpp>

#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/ColliderComponent.hpp>

#include <stdexcept>
#include <typeinfo>
#include <utility>

namespace bg2e::scene {

GeometryBuilderComponent::GeometryBuilderComponent(geobuild::Recipe recipe, geobuild::SavedSurfaceGroups groups)
    : _recipe(std::move(recipe)), _groups(std::move(groups))
{
}

const geobuild::Recipe& GeometryBuilderComponent::recipe() const
{
    return _recipe;
}

const geobuild::SavedSurfaceGroups& GeometryBuilderComponent::surfaceGroups() const
{
    return _groups;
}

const DrawableComponent* GeometryBuilderComponent::outputOwner() const
{
    return _owner && _ownsDrawable ? _owner->drawable() : nullptr;
}

const ColliderComponent* GeometryBuilderComponent::colliderOutput() const
{
    auto* collider = _owner ? _owner->getComponent<ColliderComponent>() : nullptr;
    return _ownsCollider && collider && collider->bakedSurface() ? collider : nullptr;
}

const std::string& GeometryBuilderComponent::recipeDiagnostic() const
{
    return _recipeDiagnostic;
}

std::shared_ptr<Component> GeometryBuilderComponent::clone() const
{
    auto copy = std::make_shared<GeometryBuilderComponent>(_recipe, _groups);
    copy->setPriority(priority());
    copy->setIgnoreSerialization(ignoreSerialization());
    copy->_destination = _destination;
    copy->_collision = _collision;
    copy->_ownsCollider = _ownsCollider;
    copy->_ownsDrawable = _ownsDrawable;
    copy->_recipeDiagnostic = _recipeDiagnostic;
    copy->_unusableRepresentation = _unusableRepresentation;
    return copy;
}

void GeometryBuilderComponent::collectDependencyIssues(const ComponentValidationContext&,
    std::vector<ComponentIssue>& issues) const
{
    if (_ownsCollider && !colliderOutput())
    {
        issues.push_back({"geometry-builder.collider.missing", ComponentIssueSeverity::Warning,
            "The generated collider is missing.", "Apply the Volume draft to rebuild collision geometry.", {}});
    }
    if (!_recipeDiagnostic.empty())
    {
        issues.push_back({"geometry-builder.recipe.unusable", ComponentIssueSeverity::Warning,
            _recipeDiagnostic, "Use a compatible recipe reader to recover the editable definition.", {}});
    }
}

void GeometryBuilderComponent::validatePlacement(Node& node,
    const std::vector<std::shared_ptr<Component>>& components, bool restoring)
{
    const GeometryBuilderComponent* builder = nullptr;
    for (const auto& component : components)
    {
        if (const auto* candidate = dynamic_cast<const GeometryBuilderComponent*>(component.get()))
        {
            if (builder || (candidate->ownerNode() && candidate->ownerNode() != &node))
            {
                throw std::invalid_argument("A geometry builder requires a unique node attachment");
            }
            builder = candidate;
        }
    }
    if (!builder)
    {
        return;
    }

    const DrawableComponent* output = nullptr;
    for (const auto& component : components)
    {
        const auto* candidate = dynamic_cast<const DrawableRenderComponent*>(component.get());
        if (!candidate || !candidate->isSceneGeometry())
        {
            continue;
        }
        if (output || typeid(*candidate) != typeid(DrawableComponent) ||
            (candidate->ownerNode() && candidate->ownerNode() != &node))
        {
            throw std::invalid_argument("A geometry builder supports at most one ordinary Drawable owner");
        }
        output = static_cast<const DrawableComponent*>(candidate);
    }

    if (output && builder->_ownsDrawable && output->ownerNode() == &node && builder->ownerNode() != &node && !restoring)
    {
        throw std::invalid_argument("A new geometry builder cannot adopt an existing Drawable owner");
    }
}

BG2E_SCENE_REGISTER_COMPONENT(GeometryBuilderComponent);

}
