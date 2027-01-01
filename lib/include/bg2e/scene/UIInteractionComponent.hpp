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
    float transitionSeconds() const
    {
        return _transitionSeconds;
    }
    void setTransitionSeconds(float seconds);
    app::KeyEvent::Key freeLookKey() const
    {
        return _freeLookKey;
    }
    void setFreeLookKey(app::KeyEvent::Key key);

    ColliderComponent::Settings volume() const override;
    uint32_t triggerMask() const override
    {
        return 0xffffffffu;
    }

    static std::shared_ptr<UIInteractionComponent> active(const Scene& scene);
    bool acceptsPanelInput() const
    {
        return _session && !_returning && !_looking && _elapsed >= _transitionSeconds;
    }
    void release() noexcept;

    void keyDown(const app::KeyEvent& event) override;
    void keyUp(const app::KeyEvent& event) override;
    void relativeMouseMove(int dx, int dy) override;
    void focusLost() override;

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
    friend class CameraComponent;
    friend class physics::SimulationDelegate;

    void advance(float seconds);
    void updateEyes();
    void stopLooking() noexcept;
    void finish(bool restore) noexcept;

    glm::vec3 _size{1, 2, 1};
    float _transitionSeconds = 0.5f;
    app::KeyEvent::Key _freeLookKey = app::KeyEvent::KeyLeftAlt;

    physics::SimulationDelegate* _session = nullptr;
    std::weak_ptr<Node> _visitor;
    std::weak_ptr<Node> _eyes;
    bool _restoreCapture = false;
    bool _returning = false;
    bool _lookHeld = false;
    bool _looking = false;
    bool _viewOverride = false;
    float _elapsed = 0;
    float _sensitivity = 0.12f;
    glm::vec2 _look{0};
    glm::mat4 _entryBody{1};
    glm::mat4 _entryEyes{1};
    glm::mat4 _entryView{1};
    glm::mat4 _startBody{1};
    glm::mat4 _startView{1};
    glm::mat4 _seat{1};
    glm::mat4 _view{1};
};

}
