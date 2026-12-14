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

namespace bg2e::physics {
class SimulationDelegate;
}

namespace bg2e::scene {

class BG2E_API CharacterControllerComponent final : public Component {
public:
    BG2E_COMPONENT_TYPE_NAME("CharacterController");

    struct Settings {
        float maxSlopeDegrees = 45;
        float stepHeight = 0.3f;
        float jumpSpeed = 5;
        uint32_t triggerMask = 0xFFFFFFFFu;
    };

    const Settings& settings() const
    {
        return _settings;
    }
    void setSettings(const Settings& settings);

    void setDesiredVelocity(glm::vec2 velocity);
    void jump();
    void stop() noexcept;
    void simulationStarted() override;
    void simulationStopped() noexcept override;

    bool isGrounded() const;
    glm::vec3 velocity() const;

    physics::CharacterSettings configuration() const;
    void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const override;

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

private:
    friend class physics::SimulationDelegate;

    physics::CharacterIntent consumeIntent();
    void publishState(const physics::CharacterState& state);

    Settings _settings;
    physics::CharacterIntent _intent;
    physics::CharacterState _state;
};

}
