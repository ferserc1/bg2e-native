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

class BG2E_API TriggerComponent final : public TriggerBaseComponent {
public:
    BG2E_COMPONENT_TYPE_NAME("Trigger");

    struct Settings {
        Kind kind = Kind::Box;
        glm::vec3 size{1};
        float radius = 0.5f;
        float height = 2;
        glm::vec3 offset{0};
        glm::vec3 rotation{0};
        uint32_t triggerMask = 0xFFFFFFFFu;

        ColliderComponent::Settings volume() const
        {
            return {kind, size, radius, height, offset, rotation};
        }

        bool operator==(const Settings&) const = default;
    };

    const Settings& settings() const
    {
        return _settings;
    }
    void setSettings(const Settings& settings);

    ColliderComponent::Settings volume() const override
    {
        return _settings.volume();
    }
    uint32_t triggerMask() const override
    {
        return _settings.triggerMask;
    }
    physics::Geometry geometry(physics::Pose& domainPose) const;

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

private:
    bool broadcastsTriggerEvents() const override
    {
        return true;
    }

    Settings _settings;
};

}
