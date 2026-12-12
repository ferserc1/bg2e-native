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

#include <bg2e/physics/all.hpp>
#include <bg2e/scene/Component.hpp>

namespace bg2e::scene {

class PhysicsDomainComponent;
class RigidBodyComponent;

class BG2E_API ColliderComponent final : public Component {
public:
    BG2E_COMPONENT_TYPE_NAME("Collider");

    enum class Kind { Box, Sphere, Capsule, Cylinder, ConvexHull, TriangleMesh };

    struct Settings {
        Kind kind = Kind::Box;
        glm::vec3 size{1}; // Full box extents in metres.
        float radius = 0.5f;
        float height = 2; // Full Y extent, including both capsule caps.
        glm::vec3 offset{0};
        glm::vec3 rotation{0}; // XYZ Euler angles in degrees.
        float friction = 0.5f; // Used only when there is no body owner.
        float restitution = 0;

        bool operator==(const Settings&) const = default;
    };

    const Settings& settings() const
    {
        return _settings;
    }
    void setSettings(const Settings& settings);

    RigidBodyComponent* bodyOwner() const;
    PhysicsDomainComponent* domain() const;
    bool usesMesh() const;
    // Builder-owned, immutable local triangles, independent of visual submeshes.
    const std::shared_ptr<const physics::TriangleMesh>& bakedSurface() const
    {
        return _bakedSurface;
    }

    // Express the piece in its unscaled body frame or in domain coordinates.
    glm::mat4 relativeMatrix() const;
    physics::ShapePart buildPart(const physics::Runtime& runtime) const;

    void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const override;

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

private:
    friend class GeometryBuilderComponent;
    std::shared_ptr<const physics::TriangleMesh> _bakedSurface;
    Settings _settings;
};

}
