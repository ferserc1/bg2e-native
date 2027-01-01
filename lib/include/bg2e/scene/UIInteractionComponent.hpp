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

#include <bg2e/scene/TriggerBaseComponent.hpp>

namespace bg2e::scene {

class BG2E_API UIInteractionComponent final : public TriggerBaseComponent {
public:
    BG2E_COMPONENT_TYPE_NAME("UIInteraction");

    UIInteractionComponent() = default;
    UIInteractionComponent(const UIInteractionComponent&) = delete;
    UIInteractionComponent& operator=(const UIInteractionComponent&) = delete;

    glm::vec3 size() const
    {
        return _size;
    }
    void setSize(glm::vec3 value);

    ColliderComponent::Settings volume() const override;
    uint32_t triggerMask() const override
    {
        return 0xffffffffu;
    }

    static std::shared_ptr<UIInteractionComponent> active(const Scene& scene);
    void release() noexcept;

    void simulationStopped() noexcept override;
    void willRemoveFromNode(Node*) override;

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

protected:
    void onSensorEnter(std::weak_ptr<Node> other) override;
    void onSensorExit(std::weak_ptr<Node> other) override;

private:
    friend class Scene;
    void finish(bool restore) noexcept;

    glm::vec3 _size{1, 2, 1};
    physics::SimulationDelegate* _session = nullptr;
    std::weak_ptr<Node> _visitor;
    bool _restoreCapture = false;
};

}
