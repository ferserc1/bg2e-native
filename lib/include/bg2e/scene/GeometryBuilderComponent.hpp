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

#include <bg2e/draw/DrawableCache.hpp>
#include <bg2e/geobuild/Groups.hpp>
#include <bg2e/scene/Component.hpp>

namespace bg2e::geobuild {
struct SurfaceVertices;
}

namespace bg2e::scene {

class DrawableComponent;
class ColliderComponent;

class BG2E_API GeometryBuilderComponent final : public Component {
    friend class Node;

  public:
    BG2E_COMPONENT_TYPE_NAME("GeometryBuilderComponent");

    enum class Destination { Drawable, Collider, Both };
    enum class Collision { TriangleMesh, ConvexHull };

    GeometryBuilderComponent() = default;
    GeometryBuilderComponent(geobuild::Recipe recipe, geobuild::SavedSurfaceGroups groups);

    const geobuild::Recipe& recipe() const;
    const geobuild::SavedSurfaceGroups& surfaceGroups() const;
    Destination destination() const
    {
        return _destination;
    }
    Collision collision() const
    {
        return _collision;
    }
    const DrawableComponent* outputOwner() const;
    const ColliderComponent* colliderOutput() const;
    // Nonempty when the baked owner was retained but the recipe could not be read.
    const std::string& recipeDiagnostic() const;

    // The surface and groups must belong to the supplied authored recipe.
    // Reuse the same baked surface for regrouping. Call at a stopped graphics
    // boundary on the resource-update thread, with frame producers stopped.
    [[nodiscard]] draw::DrawableCacheDiagnostic publish(geobuild::Recipe recipe,
        const geobuild::SurfaceVertices& surface, const geobuild::SurfaceGroups& groups, draw::Engine& engine);

    // A CPU-only publication needs no engine unless it retires a live drawable.
    [[nodiscard]] draw::DrawableCacheDiagnostic publish(geobuild::Recipe recipe,
        const geobuild::SurfaceVertices& surface, const geobuild::SurfaceGroups& groups,
        Destination destination, Collision collision, draw::Engine* engine = nullptr);

    std::shared_ptr<Component> clone() const override;

    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& basePath) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& basePath) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& basePath) override;
    void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const override;

  private:
    static void validatePlacement(Node& node, const std::vector<std::shared_ptr<Component>>& components,
        bool restoring);

    Destination _destination = Destination::Drawable;
    Collision _collision = Collision::TriangleMesh;
    bool _ownsCollider = false;
    bool _ownsDrawable = true; // Legacy files store the owner as an ordinary sibling.
    geobuild::Recipe _recipe;
    geobuild::SavedSurfaceGroups _groups;
    std::string _recipeDiagnostic;
    std::shared_ptr<const json::JsonNode> _unusableRepresentation;
};

}
