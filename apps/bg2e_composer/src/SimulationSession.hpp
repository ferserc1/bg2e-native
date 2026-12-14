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

#include <bg2e/physics/SimulationDelegate.hpp>

namespace bg2e_composer {

class SimulationSession final : public bg2e::physics::SimulationDelegate {
public:
    explicit SimulationSession(std::shared_ptr<bg2e::scene::Node> root);
    ~SimulationSession() override;

    std::shared_ptr<bg2e::scene::Node> authored;
    std::shared_ptr<bg2e::scene::Node> preview;

    void raisePlatform(const bg2e::scene::Node& owner);
    void moveDomain(size_t index, float offset, float yawDegrees);
    void moveCamera(float metres);
    bg2e::scene::Node* visitor() const;
    void teleportVisitor(glm::dvec3 feet);
    void advance(float seconds)
    {
        update(seconds);
    }

private:
    struct MaterialCacheState {
        ~MaterialCacheState();

        void enable(bg2e::scene::Node& node);
        void enable(const std::shared_ptr<bg2e::draw::MaterialBase>& material);

        std::unordered_map<std::shared_ptr<bg2e::draw::MaterialBase>, bool> previous;
    };

    MaterialCacheState _materialCache;
};

}
