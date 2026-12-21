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

#include <bg2e/draw/RenderQueueVisitor.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/LightComponent.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <bg2e/base/SolarLight.hpp>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace bg2e::draw {
RenderQueueVisitor::RenderQueueVisitor()
{
    _ignoreDisabled = true;
}

void RenderQueueVisitor::enqueue(scene::Node* root, Engine& engine, RenderQueue& queue, bool forPicking)
{
    if (!root || _queue)
    {
        throw std::invalid_argument("Draw extraction needs a root and cannot be reentrant");
    }
    RenderQueue next;
    _forPicking = forPicking;
    next.beginFrame(engine);
    for (auto* ancestor = root->parent(); ancestor; ancestor = ancestor->parent())
    {
        if (_ignoreDisabled && ancestor->disabled())
        {
            queue = std::move(next);
            return;
        }
    }
    _world = root->parent() ? root->parent()->worldMatrix() : glm::mat4{1};
    auto* ownerScene = root->sceneRoot()->scene();
    _explicitEnvironment = ownerScene && ownerScene->hasExplicitMainEnvironment();
    _activeEnvironment = _explicitEnvironment ? ownerScene->mainEnvironment() : nullptr;
    if (auto* selected = _activeEnvironment)
    {
        auto intent = std::dynamic_pointer_cast<scene::EnvironmentComponent>(selected->clone());
        if (!intent)
        {
            throw std::logic_error("Environment clone must preserve its component type");
        }
        next.setEnvironment(std::move(intent));
    }
    _stack.clear();
    _queue = &next;
    try
    {
        root->accept(this);
        if (!_stack.empty())
        {
            throw std::logic_error("Cancelled draw extraction did not complete its traversal");
        }
    }
    catch (...)
    {
        _queue = nullptr;
        _stack.clear();
        _world = glm::mat4{1};
        throw;
    }
    _queue = nullptr;
    _stack.clear();
    _world = glm::mat4{1};
    queue = std::move(next);
}

void RenderQueueVisitor::visit(scene::Node* node)
{
    if (!_queue)
    {
        throw std::logic_error("Use RenderQueueVisitor::enqueue to initialize extraction");
    }
    _stack.push_back(_world);
    if (node->transform())
    {
        _world *= node->transform()->matrix();
    }
    if (auto* component = node->drawableRender(); component && component != _excludedDrawable)
    {
        auto* instance = dynamic_cast<scene::DrawableInstanceComponent*>(component);
        auto* text = dynamic_cast<scene::TextComponent*>(component);
        const bool include = component->renderable(_forPicking);
        if (component->geometry() && include)
        {
            const auto enqueue = [&]()
            {
                if (!component->resourcesLoaded())
                {
                    throw std::logic_error("Load draw resources before extraction");
                }
                for (uint32_t i = 0; i < component->submeshesCount(); ++i)
                {
                    _queue->enqueue(*node, *component, i, _world * component->submeshTransform(i));
                }
            };
            if (text || instance)
            {
                try
                {
                    enqueue();
                }
                catch (...)
                {
                    if (text)
                    {
                        text->reportRenderFailure();
                    }
                    else
                    {
                        instance->reportRenderFailure();
                    }
                    // No upload or repair in traversal.
                }
            }
            else
            {
                enqueue();
            }
        }
        else if (auto* owner = dynamic_cast<scene::DrawableComponent*>(component); owner && include && !owner->resourcePath().empty())
        {
            throw std::logic_error("Load unresolved draw resources before extraction");
        }
    }
    if (auto* environment = node->environment(); environment && !_queue->environment() && !_explicitEnvironment)
    {
        _activeEnvironment = environment;
        auto intent = std::dynamic_pointer_cast<scene::EnvironmentComponent>(environment->clone());
        if (!intent)
        {
            throw std::logic_error("Environment clone must preserve its component type");
        }
        _queue->setEnvironment(std::move(intent));
    }
    if (auto* component = node->light(); component && component->light().type() != base::Light::TypeDisabled)
    {
        auto& uniforms = _queue->lights();
        if (uniforms.count.x >= MaxLights)
        {
            throw std::length_error("Draw light ABI supports at most eight enabled lights");
        }
        const auto& light = component->light();
        if (light.type() != base::Light::TypeOmni && light.type() != base::Light::TypeSpot && light.type() != base::Light::TypeDirectional && light.type() != base::Light::TypeSun)
        {
            throw std::invalid_argument("Unsupported draw light type");
        }
        const auto direction = glm::mat3(_world) * glm::vec3(0, 0, 1);
        const float length = glm::length(direction);
        const auto position = _world * glm::vec4(0, 0, 0, 1);
        if (!std::isfinite(length) || length < 1e-12f)
        {
            // A zero scale on this node or an ancestor can collapse the light axis.
            return;
        }
        auto& data = uniforms.lights[uniforms.count.x];
        data.positionIntensity = {glm::vec3(position), light.intensity()};
        const auto& color = light.color();
        data.color = {color.r, color.g, color.b, color.a};
        data.directionAngle = {direction / length, light.spotAngle()};
        data.parameters = {light.spotCutoff(), light.sourceSize(), 0, 0};
        data.flags = {uint32_t(light.type()), light.castShadows() ? 1u : 0u, light.shadowSamples(), light.affectsReflections() ? 1u : 0u};
        if (light.type() == base::Light::TypeSun)
        {
            const bool linked = node->environment() && node->environment() == _activeEnvironment &&
                _activeEnvironment->environmentImage().empty();
            const auto solar = linked ? _queue->environment()->solarState() : base::evaluateSolarLight(light, direction, false);
            data.positionIntensity.w = solar.intensity;
            data.color = glm::vec4(solar.color, color.a);
            data.parameters.y = solar.size;
            data.parameters.z = solar.distanceMillionKm;
            data.parameters.w = solar.atmosphere ? 1.0f : 0.0f;
        }
        for (const auto& vector : {data.positionIntensity, data.color, data.directionAngle, data.parameters})
        {
            for (int i = 0; i < 4; ++i)
            {
                if (!std::isfinite(vector[i]))
                {
                    throw std::invalid_argument("Light uniforms must be finite");
                }
            }
        }
        ++uniforms.count.x;
    }

}

void RenderQueueVisitor::didVisit(scene::Node*)
{
    if (!_queue || _stack.empty())
    {
        throw std::logic_error("Unbalanced draw visitor traversal");
    }
    _world = _stack.back();
    _stack.pop_back();
}
}
