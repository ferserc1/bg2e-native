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

#include <bg2e/scene/Component.hpp>

namespace bg2e::scene {

// Authored settings only. Each simulation owns its own domain worlds.
class BG2E_API PhysicsDomainComponent final : public Component {
public:
    BG2E_COMPONENT_TYPE_NAME("PhysicsDomain");

    enum class UpdateFrequency { Hz30 = 30, Hz60 = 60, Hz120 = 120, Hz240 = 240 };

    const glm::vec3& gravity() const
    {
        return _gravity;
    }
    void setGravity(const glm::vec3& gravity);

    // Zero disables distance suspension. Distances are measured from the domain origin.
    float suspensionDistance() const
    {
        return _suspensionDistance;
    }
    void setSuspensionDistance(float metres);

    UpdateFrequency updateFrequency() const
    {
        return _updateFrequency;
    }
    void setUpdateFrequency(UpdateFrequency frequency);

    glm::mat4 relativeMatrix(Node* node) const;
    glm::mat4 relativeRigidMatrix(Node* node) const;
    glm::vec3 relativePosition(Node* node) const;
    glm::vec3 relativePosition(Node* node, const glm::vec3& point) const;
    glm::vec3 relativeVector(Node* node, const glm::vec3& vector) const;
    glm::vec3 relativeDirection(Node* node, const glm::vec3& direction) const;
    glm::vec3 rightVector(Node* node) const;
    glm::vec3 upVector(Node* node) const;
    glm::vec3 forwardVector(Node* node) const;

    std::string frameError() const;
    void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const override;

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

private:
    float _suspensionDistance = 0;
    glm::vec3 _gravity{0, -9.8f, 0};
    UpdateFrequency _updateFrequency = UpdateFrequency::Hz60;
};

}
