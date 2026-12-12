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
#include <stdexcept>

namespace bg2e::scene {

void PhysicsDomainComponent::setGravity(const glm::vec3& gravity)
{
    if (!std::isfinite(gravity.x) || !std::isfinite(gravity.y) || !std::isfinite(gravity.z))
    {
        throw std::invalid_argument("Domain gravity must be finite");
    }
    _gravity = gravity;
}

namespace {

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
    deserializeCommon(data);
}

std::shared_ptr<json::JsonNode> PhysicsDomainComponent::serialize(const std::filesystem::path& base)
{
    auto data = Component::serialize(base);
    data->objectValue()["gravity"] = json::JSON(_gravity);
    data->objectValue()["suspensionDistance"] = json::JSON(_suspensionDistance);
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
        type.property("suspensionDistance", &PhysicsDomainComponent::suspensionDistance,
            &PhysicsDomainComponent::setSuspensionDistance).displayName("Suspend beyond (m, 0 = off)");
    });
}

}
