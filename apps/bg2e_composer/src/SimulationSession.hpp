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

#include "SimulationBody.hpp"

#include <bg2e/physics/all.hpp>
#include <bg2e/scene/Scene.hpp>

#include <unordered_map>

namespace bg2e_composer {

class SimulationJobs;

// The document, command dispatcher and selection stay bound to the authored tree.
// Only the renderer switches roots. No simulated state is copied back.
class SimulationSession final {
public:
    explicit SimulationSession(std::shared_ptr<bg2e::scene::Node> root);
    ~SimulationSession();

    std::shared_ptr<bg2e::scene::Node> authored;
    std::shared_ptr<bg2e::scene::Node> preview;

    size_t domainCount() const
    {
        return _domains.size();
    }
    bg2e::physics::World& world(size_t index)
    {
        return *_domains.at(index).world;
    }

    bg2e::scene::Node& domainNode(size_t index) const
    {
        return *_domains.at(index).node;
    }
    bool suspended(size_t index) const
    {
        return _domains.at(index).paused;
    }
    const std::vector<bg2e::scene::Node*>& rigidOwners() const
    {
        return _rigidOwners;
    }

    // Only the session thread may call these between synchronous steps.
    void setPlayer(std::weak_ptr<bg2e::scene::Node> player);
    void transfer(const bg2e::scene::Node& owner, size_t destination);
    void raisePlatform(const bg2e::scene::Node& owner);
    void drivePlatform(const bg2e::scene::Node& owner);
    void moveDomain(size_t index, float offset, float yawDegrees);
    void moveCamera(float metres);

    bg2e::physics::BodyHandle body(const bg2e::scene::Node& owner) const;
    bg2e::scene::Node* visitor() const;
    void visitorInput(glm::vec2 axes, glm::vec2 mouseDelta, bool jump);
    void clearVisitorInput();
    void teleportVisitor(glm::dvec3 feet);
    void advance(float seconds);

private:
    struct Domain {
        std::shared_ptr<bg2e::scene::Node> node;
        std::unique_ptr<bg2e::physics::World> world;
        std::vector<SimulationBody*> bodies{};
        double elapsed = 0;
        bool paused = false;
        bool due = false;
    };

    struct Character {
        std::shared_ptr<bg2e::scene::Node> node;
        size_t domain;
        bg2e::physics::CharacterSettings settings;
        bg2e::physics::CharacterHandle handle{};
        glm::vec3 command{0};
    };

    void prepareVisitor(Character& character);
    void publishCharacter(Character& character);
    void transferCharacter(Character& character, size_t destination);

    std::vector<Character> _characters;
    bg2e::scene::Node* _eyes = nullptr;
    glm::vec2 _axes{0};
    bool _jump = false;

    bg2e::physics::Runtime _runtime;
    std::shared_ptr<bg2e::scene::Scene> _scene;
    std::vector<Domain> _domains;
    std::vector<std::unique_ptr<SimulationBody>> _bodies;
    std::unordered_map<const bg2e::scene::Node*, SimulationBody*> _owners;
    std::vector<bg2e::scene::Node*> _rigidOwners;
    std::weak_ptr<bg2e::scene::Node> _player;
    std::vector<bg2e::physics::World*> _batch;
    std::unique_ptr<SimulationJobs> _jobs;
};

}
