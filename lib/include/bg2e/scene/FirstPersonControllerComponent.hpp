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
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <unordered_set>

namespace bg2e::scene {

class BG2E_API FirstPersonControllerComponent final : public PlayerControllerComponent {
public:
    BG2E_COMPONENT_TYPE_NAME("FirstPersonController");

    enum class JumpKey { Space, E, J };

    struct Settings {
        float speed = 3;
        float sensitivity = 0.12f;
        float pitchLimit = 85;
        JumpKey jumpKey = JumpKey::Space;
    };

    const Settings& settings() const
    {
        return _settings;
    }
    void setSettings(const Settings& settings);

    Node* eyes() const;
    void applyInput(glm::vec2 axes, glm::vec2 mouseDelta, bool jump);
    void simulationStarted() override;
    void simulationStopped() noexcept override;
    void activated() override;
    void deactivated() noexcept override;

    bool usesRelativeMouse() const override
    {
        return true;
    }
    void mouseCaptureLost() noexcept override;

    void keyDown(const app::KeyEvent& event) override;
    void keyUp(const app::KeyEvent& event) override;
    void relativeMouseMove(int dx, int dy) override;
    void focusLost() override;

    void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const override;

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

private:
    void updateMovement(bool jump, glm::vec2 mouseDelta = glm::vec2(0));
    void clearMovement() noexcept;

    Settings _settings;
    bool _started = false;
    std::unordered_set<app::KeyEvent::Key> _keys;
};

}
