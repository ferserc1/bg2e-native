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

#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>

#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/UIInteractionComponent.hpp>
#include "RigidBodyFrame.hpp"
#include <stdexcept>
#include <typeinfo>

namespace bg2e::scene {

CameraComponent::CameraComponent()
{
}

CameraComponent::~CameraComponent()
{
}

std::shared_ptr<Component> CameraComponent::clone() const
{
    auto copy = std::make_shared<CameraComponent>(*this);
    copy->_owner = nullptr;
    if (const auto* projection = _camera.projection())
    {
        auto independent = projection->clone();
        const auto* independentProjection = independent.get();
        if (!independentProjection || independentProjection == projection ||
            typeid(*independentProjection) != typeid(*projection))
        {
            throw std::logic_error("Projection clone must preserve its concrete type and independent state");
        }
        copy->setProjection(std::move(independent));
    }
    return copy;
}

void CameraComponent::resizeViewport(const math::Viewport& vp)
{
    auto proj = _camera.projection();
    if (proj)
    {
        proj->setViewport(vp);
    }
}

const glm::mat4& CameraComponent::viewMatrix() const
{
    if (ownerNode())
    {
        // A camera mounted directly on a character cannot tilt or change eye
        // height through its node without also transforming the physics capsule.
        auto* world = ownerNode()->scene();
        auto station = world ? UIInteractionComponent::active(*world) : nullptr;
        if (station && station->_viewOverride && station->_eyes.lock().get() == ownerNode())
        {
            if (auto* domain = station->physicsDomainNode())
            {
                const auto pose = domain->worldMatrix() * station->_view;
                if (detail::invertibleAffine(pose))
                {
                    _viewMatrix = glm::inverse(pose);
                }
                return _viewMatrix;
            }
        }
        _viewMatrix = ownerNode()->invertedWorldMatrix();
    }
    return _viewMatrix;
}

void CameraComponent::update(float /* delta */)
{
    _camera.updateProjectionMatrix();
}

void CameraComponent::deserialize(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& /* basePath */)
{
    deserializeCommon(jsonData);
    json::ObjectReader reader(jsonData);
    if (auto camera = reader.getObject("cameraData"))
    {
        _camera.deserialize(camera->node());
    }
}

std::shared_ptr<json::JsonNode> CameraComponent::serialize(const std::filesystem::path& basePath)
{
    using namespace bg2e::json;
    auto compData = Component::serialize(basePath);
    JsonObject& obj = compData->objectValue();

    obj["cameraData"] = _camera.serialize();

    return compData;
}

std::shared_ptr<json::JsonNode> CameraComponent::serializeReferences(const std::filesystem::path& basePath)
{
    return CameraComponent::serialize(basePath);
}

BG2E_SCENE_REGISTER_COMPONENT(CameraComponent);

}
