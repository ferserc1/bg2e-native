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

namespace bg2e::scene {

class BG2E_API RigidBodyComponent final : public Component {
public:
    BG2E_COMPONENT_TYPE_NAME("RigidBody");

    enum class Mode { Dynamic, Kinematic };

    struct Settings {
        Mode mode = Mode::Dynamic;
        bool useDensity = false;
        float mass = 1;
        float density = 1000;
        float friction = 0.5f;
        float restitution = 0;
        float linearDamping = 0.05f;
        float angularDamping = 0.05f;
        bool allowSleep = true;
        glm::vec3 linearVelocity{0};
        glm::vec3 angularVelocity{0};
        uint32_t triggerMask = 0xFFFFFFFFu;
        physics::MotionQuality motionQuality = physics::MotionQuality::Discrete;

        bool operator==(const Settings&) const = default;
    };

    struct Frame {
        physics::Pose pose;
        glm::vec3 scale;
    };

    const Settings& settings() const
    {
        return _settings;
    }
    void setSettings(const Settings& settings);

    // The frame includes all transforms below the nearest physics domain.
    Frame frame() const;
    physics::BodySettings bodySettings() const;

    void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const override;

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

private:
    Settings _settings;
};

}
