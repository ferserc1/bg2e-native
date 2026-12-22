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

#include <bg2e/scene/PlayerControllerComponent.hpp>
#include "SimulationSession.hpp"
#include "EvaluatedSceneSnapshot.hpp"

#include <bg2e/draw/MaterialBase.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/detail/ProjectSceneHost.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>

#include <cmath>
#include <stdexcept>
#include <utility>

namespace bg2e_composer {
namespace {

using Node = bg2e::scene::Node;
using DomainComponent = bg2e::scene::PhysicsDomainComponent;
using Player = bg2e::scene::PlayerControllerComponent;

}

SimulationSession::MaterialCacheState::~MaterialCacheState()
{
    for (const auto& [material, enabled] : previous)
    {
        material->setUseTextureCache(enabled);
    }
}

void SimulationSession::MaterialCacheState::enable(const std::shared_ptr<bg2e::draw::MaterialBase>& material)
{
    if (material && previous.try_emplace(material, material->useTextureCache()).second)
    {
        material->setUseTextureCache(true);
    }
}

void SimulationSession::MaterialCacheState::enable(Node& node)
{
    if (auto* drawable = node.drawableRender(); drawable && drawable->resourcesLoaded())
    {
        for (uint32_t i = 0; i < drawable->submeshesCount(); ++i)
        {
            enable(drawable->drawMaterial(i));
        }
        // The shared resource supplies the policy during initial instance binding.
        if (auto* instance = node.drawableInstance())
        {
            const auto& handle = instance->resourceHandle();
            const auto cache = handle.context();
            if (auto resource = cache ? cache->resolve(handle) : nullptr)
            {
                for (const auto& material : resource->materials())
                {
                    enable(material);
                }
            }
        }
    }
    for (const auto& child : node.children())
    {
        enable(*child);
    }
}

SimulationSession::SimulationSession(std::shared_ptr<Node> root) : authored(std::move(root))
{
    if (!authored || authored->disabled() || authored->parent() || !authored->scene())
    {
        throw std::invalid_argument("Simulation requires an active scene root");
    }
    auto* source = authored->scene();
    auto* camera = source->configuredMainCamera();
    if (!camera->projection())
    {
        throw std::invalid_argument("Simulation requires a camera with a projection");
    }
    _materialCache.enable(*authored);
    EvaluatedSceneSnapshot snapshot(authored, true);
    while (!snapshot.advance())
    {
        // Finish copying at the settled frame boundary.
    }
    if (!snapshot.warnings.empty())
    {
        throw std::runtime_error(snapshot.warnings);
    }
    preview = snapshot.nodes.at(authored.get());
    snapshot.scene->setMainCamera(snapshot.nodes.at(camera->ownerNode())->camera());
    if (source->hasPlayerSelection())
    {
        auto* player = source->mainPlayer();
        snapshot.scene->setMainPlayer(player ?
            snapshot.nodes.at(player->ownerNode())->getComponent<Player>() : nullptr);
    }
    bg2e::scene::detail::ProjectSceneHost::copyIdentity(*snapshot.scene, *source);
    start(snapshot.scene);
}

SimulationSession::~SimulationSession()
{
    stop();
}

void SimulationSession::raisePlatform(const Node& owner)
{
    drivePlatform(owner, {0, 2, 0});
}

void SimulationSession::moveDomain(size_t index, float offset, float yawDegrees)
{
    auto& node = domainNode(index);
    if (!std::isfinite(offset) || !std::isfinite(yawDegrees))
    {
        throw std::invalid_argument("Invalid domain movement");
    }
    if (!node.transform())
    {
        node.addComponent(new bg2e::scene::TransformComponent());
    }
    auto matrix = node.transform()->matrix();
    matrix[3].x += offset;
    node.transform()->setMatrix(glm::rotate(matrix, glm::radians(yawDegrees), glm::vec3(0, 1, 0)));
}

void SimulationSession::moveCamera(float metres)
{
    auto* camera = scene()->mainCamera()->ownerNode();
    if (visitor() || !std::isfinite(metres) || ownsBody(*camera) || camera->getComponent<DomainComponent>())
    {
        throw std::invalid_argument("Move a separate preview camera");
    }
    if (!camera->transform())
    {
        camera->addComponent(new bg2e::scene::TransformComponent());
    }
    auto matrix = camera->transform()->matrix();
    const float length = glm::length(glm::vec3(camera->worldMatrix()[2]));
    if (!(length > 0))
    {
        throw std::invalid_argument("Invalid camera direction");
    }
    matrix[3] -= matrix[2] * (metres / length);
    camera->transform()->setMatrix(matrix);
}

Node* SimulationSession::visitor() const
{
    auto* player = scene()->activePlayer();
    return player ? player->ownerNode() : nullptr;
}

void SimulationSession::teleportVisitor(glm::dvec3 feet)
{
    if (auto* node = visitor())
    {
        teleport(*node, feet);
    }
}

}
