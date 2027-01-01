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

#include <bg2e/scene/ColliderComponent.hpp>

namespace bg2e::physics {
class SimulationDelegate;
}

namespace bg2e::scene {

// One independently tracked primitive sensor per component, in the nearest physics domain.
class BG2E_API TriggerBaseComponent : public Component {
public:
    using Kind = ColliderComponent::Kind;

    virtual ColliderComponent::Settings volume() const = 0;
    virtual uint32_t triggerMask() const = 0;

    void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const override;

protected:
    // Only contacts of this sensor arrive here, after the frame's fixed steps.
    // The visitor may already have expired when an exit is delivered.
    virtual void onSensorEnter(std::weak_ptr<Node> /* otherNode */)
    {
    }
    virtual void onSensorExit(std::weak_ptr<Node> /* otherNode */)
    {
    }

    // Opt in to the conventional onTriggerEnter/Exit broadcast on both nodes.
    virtual bool broadcastsTriggerEvents() const
    {
        return false;
    }

private:
    friend class physics::SimulationDelegate;

    const char* sensorGeometry(physics::Pose& pose, physics::Geometry& geometry) const;
};

}
