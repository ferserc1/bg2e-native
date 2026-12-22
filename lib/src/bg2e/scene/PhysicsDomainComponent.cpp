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

#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/reflection/Registration.hpp>

#include <cmath>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace bg2e::scene {

glm::mat4 PhysicsDomainComponent::relativeMatrix(Node* node) const
{
    auto* domain = ownerNode();
    if (!domain || !node || domain->sceneRoot() != node->sceneRoot())
    {
        throw std::invalid_argument("Domain and source must belong to the same tree");
    }
    glm::mat4 matrix(1.0f);
    for (auto* current = node; current; current = current->parent())
    {
        if (current == domain)
        {
            return matrix;
        }
        if (auto* transform = current->transform())
        {
            matrix = transform->matrix() * matrix;
        }
    }
    return domain->invertedWorldMatrix() * matrix;
}

glm::mat4 PhysicsDomainComponent::relativeRigidMatrix(Node* node) const
{
    const auto matrix = relativeMatrix(node);
    const auto basis = glm::mat3(matrix);
    if (!(glm::determinant(basis) > 0.0f))
    {
        throw std::invalid_argument("A rigid orientation needs a nondegenerate right-handed basis");
    }
    const auto forward = glm::normalize(basis[2]);
    const auto right = glm::normalize(glm::cross(basis[1], forward));
    glm::mat4 pose(1.0f);
    pose[0] = glm::vec4(right, 0);
    pose[1] = glm::vec4(glm::cross(forward, right), 0);
    pose[2] = glm::vec4(forward, 0);
    pose[3] = matrix[3];
    return pose;
}

glm::vec3 PhysicsDomainComponent::relativePosition(Node* node) const
{
    return glm::vec3(relativeMatrix(node)[3]);
}

glm::vec3 PhysicsDomainComponent::relativePosition(Node* node, const glm::vec3& point) const
{
    return glm::vec3(relativeMatrix(node) * glm::vec4(point, 1));
}

glm::vec3 PhysicsDomainComponent::relativeVector(Node* node, const glm::vec3& vector) const
{
    return glm::mat3(relativeRigidMatrix(node)) * vector;
}

glm::vec3 PhysicsDomainComponent::relativeDirection(Node* node, const glm::vec3& direction) const
{
    const auto vector = relativeVector(node, direction);
    return vector == glm::vec3(0) ? vector : glm::normalize(vector);
}

glm::vec3 PhysicsDomainComponent::rightVector(Node* node) const
{
    return glm::vec3(relativeRigidMatrix(node)[0]);
}

glm::vec3 PhysicsDomainComponent::upVector(Node* node) const
{
    return glm::vec3(relativeRigidMatrix(node)[1]);
}

glm::vec3 PhysicsDomainComponent::forwardVector(Node* node) const
{
    return glm::vec3(relativeRigidMatrix(node)[2]);
}

void PhysicsDomainComponent::setGravity(const glm::vec3& gravity)
{
    if (!std::isfinite(gravity.x) || !std::isfinite(gravity.y) || !std::isfinite(gravity.z))
    {
        throw std::invalid_argument("Domain gravity must be finite");
    }
    _gravity = gravity;
}

namespace {

using Frequency = PhysicsDomainComponent::UpdateFrequency;

std::optional<Frequency> frequencyFromNumber(float hz)
{
    for (auto frequency : {Frequency::Hz30, Frequency::Hz60, Frequency::Hz120, Frequency::Hz240})
    {
        if (hz == static_cast<float>(frequency))
        {
            return frequency;
        }
    }
    return std::nullopt;
}

float checkedDistance(float metres)
{
    if (!std::isfinite(metres) || metres < 0)
    {
        throw std::invalid_argument("Suspension distance must be finite and non-negative");
    }
    return metres;
}

}

void PhysicsDomainComponent::setSuspensionDistance(float metres)
{
    _suspensionDistance = checkedDistance(metres);
}

void PhysicsDomainComponent::setUpdateFrequency(UpdateFrequency frequency)
{
    if (!frequencyFromNumber(static_cast<float>(frequency)))
    {
        std::cerr << "Invalid physics domain update frequency\n";
        return;
    }
    _updateFrequency = frequency;
}

std::string PhysicsDomainComponent::frameError() const
{
    // Test every link so compensating scales cannot conceal a non-rigid parent.
    constexpr float tolerance = 1e-5f;
    for (auto* node = ownerNode(); node; node = node->parent())
    {
        if (!node->transform())
        {
            continue;
        }
        const auto& m = node->transform()->matrix();
        const auto error = [node](const char* reason)
        {
            return "Physics domain frame at '" + node->name() + "' " + reason;
        };
        for (int i = 0; i < 4; ++i)
        {
            for (int j = 0; j < 4; ++j)
            {
                if (!std::isfinite(m[i][j]))
                {
                    return error("contains non-finite values");
                }
            }
            if (std::abs(m[i].w - (i == 3 ? 1.0f : 0.0f)) > tolerance)
            {
                return error("is not affine");
            }
        }
        const glm::mat3 basis(m);
        const float determinant = glm::determinant(basis);
        if (!std::isfinite(determinant) || std::abs(determinant) < tolerance)
        {
            return error("is singular");
        }
        const auto gram = glm::transpose(basis) * basis;
        if (std::abs(gram[0][1]) > tolerance || std::abs(gram[0][2]) > tolerance ||
            std::abs(gram[1][2]) > tolerance)
        {
            return error("contains shear");
        }
        if (determinant < 0 || std::abs(gram[0][0] - 1) > tolerance ||
            std::abs(gram[1][1] - 1) > tolerance || std::abs(gram[2][2] - 1) > tolerance)
        {
            return error("contains scale or reflection");
        }
    }
    return {};
}

void PhysicsDomainComponent::collectDependencyIssues(const ComponentValidationContext&,
    std::vector<ComponentIssue>& issues) const
{
    if (auto message = frameError(); !message.empty())
    {
        issues.push_back({"physics.domain.frame", ComponentIssueSeverity::Error, message,
            "Use only translation and rotation on this node and its ancestors."});
    }
}

std::shared_ptr<Component> PhysicsDomainComponent::clone() const
{
    auto copy = std::make_shared<PhysicsDomainComponent>(*this);
    copy->_owner = nullptr;
    return copy;
}

void PhysicsDomainComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    json::ObjectReader reader(data);
    if (!reader.isValid())
    {
        throw std::invalid_argument("Invalid physics domain object");
    }
    auto value = reader.getGlmVec3("gravity");
    if (!value && data->objectValue().contains("gravity"))
    {
        throw std::invalid_argument("Domain gravity requires three numbers");
    }
    auto distance = reader.getNumber("suspensionDistance");
    if (!distance && data->objectValue().contains("suspensionDistance"))
    {
        throw std::invalid_argument("Suspension distance requires a number");
    }
    const auto metres = checkedDistance(distance.value_or(0));
    setGravity(value.value_or(glm::vec3(0, -9.8f, 0)));
    _suspensionDistance = metres;
    if (data->objectValue().contains("updateFrequency"))
    {
        const auto hz = reader.getNumber("updateFrequency");
        const auto frequency = hz ? frequencyFromNumber(*hz) : std::nullopt;
        if (frequency)
        {
            setUpdateFrequency(*frequency);
        }
        else
        {
            std::cerr << "Invalid saved physics domain update frequency; retaining previous frequency\n";
        }
    }
    else
    {
        _updateFrequency = UpdateFrequency::Hz60;
    }
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> PhysicsDomainComponent::serialize(const std::filesystem::path& base)
{
    auto data = Component::serialize(base);
    data->objectValue()["gravity"] = json::JSON(_gravity);
    data->objectValue()["suspensionDistance"] = json::JSON(_suspensionDistance);
    data->objectValue()["updateFrequency"] = json::JSON(static_cast<float>(_updateFrequency));
    return data;
}

std::shared_ptr<json::JsonNode> PhysicsDomainComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

BG2E_SCENE_REGISTER_COMPONENT(PhysicsDomainComponent);

namespace {
reflection::TypeRegistration<PhysicsDomainComponent> domainRegistration(
    [](reflection::TypeInfoBuilder<PhysicsDomainComponent>& type)
    {
        type.displayName("Physics Domain");
        type.property("gravity", &PhysicsDomainComponent::gravity, &PhysicsDomainComponent::setGravity)
            .displayName("Local gravity (m/s²)");
        type.property("updateFrequency", &PhysicsDomainComponent::updateFrequency,
            &PhysicsDomainComponent::setUpdateFrequency).displayName("Update frequency")
            .enumValue("30 Hz", Frequency::Hz30).enumValue("60 Hz", Frequency::Hz60)
            .enumValue("120 Hz", Frequency::Hz120).enumValue("240 Hz", Frequency::Hz240)
            .tooltip("Fixed physics update frequency, applied when simulation starts.");
        type.property("suspensionDistance", &PhysicsDomainComponent::suspensionDistance,
            &PhysicsDomainComponent::setSuspensionDistance).displayName("Suspend beyond (m, 0 = off)");
    });
}

}
