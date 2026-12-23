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

#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>

namespace bg2e::physics {

// One solver object per rigid owner or standalone static collider. All bindings
// refer to the simulated graph. The owning world outlives this index entry.
class SimulationBody final {
public:
    SimulationBody(bg2e::physics::World& world, std::shared_ptr<bg2e::scene::Node> owner);
    ~SimulationBody();
    SimulationBody(const SimulationBody&) = delete;
    SimulationBody& operator=(const SimulationBody&) = delete;

    void removePieces(scene::Node& root, const Runtime& runtime);
    void addPiece(std::shared_ptr<bg2e::scene::ColliderComponent> collider);
    void prepare(const bg2e::physics::Runtime& runtime);
    void publish();
    void transfer(bg2e::physics::World& destination, std::shared_ptr<bg2e::scene::Node> parent);
    void drivePlatform();
    void drivePlatform(glm::vec3 travel);
    void advancePlatform();

    bg2e::scene::Node& owner() const
    {
        return *_owner;
    }

    bg2e::physics::BodyHandle handle() const
    {
        return _handle;
    }

private:
    using Collider = bg2e::scene::ColliderComponent;
    using RigidBody = bg2e::scene::RigidBodyComponent;

    struct Piece {
        std::shared_ptr<Collider> collider;
        Collider::Settings settings;
        glm::mat4 matrix{1};
        std::shared_ptr<const bg2e::draw::Drawable::Mesh> geometry;
        uint64_t revision = 0;
        std::vector<glm::mat4> submeshes;
        bg2e::physics::ShapePart part;

        bool sourceChanged() const;
        bool changed() const;
        bool reposition(bg2e::physics::World& world, bg2e::physics::BodyHandle handle);
        void build(const bg2e::physics::Runtime& runtime);
    };

    bg2e::physics::World* _world;
    glm::vec3 _travel{0};
    double _travelSeconds = 0;
    std::shared_ptr<bg2e::scene::Node> _owner;
    std::vector<Piece> _pieces;
    RigidBody::Settings _settings;
    bg2e::physics::BodyHandle _handle;
    bool _piecesChanged = false;
    bool _invalidFrame = false;
    glm::vec3 _scale{1};
};

}
