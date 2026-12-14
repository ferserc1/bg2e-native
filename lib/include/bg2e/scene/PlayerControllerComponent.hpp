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

#include <bg2e/scene/Component.hpp>

namespace bg2e::scene {

class CameraComponent;

class BG2E_API PlayerControllerComponent : public Component {
public:
    BG2E_COMPONENT_TYPE_NAME("PlayerController");

    virtual CameraComponent* camera() const;
    bool isActivePlayer() const;
    virtual bool usesRelativeMouse() const
    {
        return false;
    }

    virtual void activated()
    {
    }
    virtual void deactivated() noexcept
    {
    }

    std::optional<ComponentIssue> checkCompatibility(const Component& other) const override;

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

private:
    mutable std::weak_ptr<Node> _cameraRoot;
    mutable std::weak_ptr<Node> _cameraNode;
    mutable uint64_t _cameraRevision = 0;
};

}
