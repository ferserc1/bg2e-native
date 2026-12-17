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

#include "../../StageScene.hpp"
#include <bg2e/manipulation/SelectionManager.hpp>
#include <map>

namespace bg2e_composer::command::geometry {

enum class Operation { ZUpToYUp, Center, PutOnFloor, CentimetersToMeters, MetersToCentimeters, ApplyTransform, ApplyScale };

// Whole-mesh edits affect every document instance sharing the CPU Mesh. Each
// shared CPU payload is transformed once and every live raster/BLAS owner gets a complete prepared version.
class GeometryEdit : public bg2e::app::Command {
  public:
    const bg2e::app::CommandInfo& info() const noexcept override;
    bg2e::app::CommandResult execute() noexcept override;
    bg2e::app::CommandResult undo() noexcept override;
    bg2e::app::CommandResult redo() noexcept override;

  protected:
    using Mesh = bg2e::draw::Drawable::Mesh;
    GeometryEdit(const std::shared_ptr<StageScene>& stage,
        const std::vector<std::weak_ptr<bg2e::scene::Node>>& nodes, Operation operation, std::function<void()> stopProducers = {});
    GeometryEdit(const std::shared_ptr<StageScene>& stage,
        const bg2e::manipulation::SelectionItem& target, const Mesh& prepared, std::function<void()> stopProducers = {}, std::function<bool()> sourceValid = {});

  private:
    struct Group {
        std::weak_ptr<Mesh> mesh;
        std::shared_ptr<const Mesh> before, after;
        glm::mat4 bake{1};
        std::vector<glm::mat4> frames;
    };
    struct Target {
        std::weak_ptr<bg2e::scene::Node> node;
        std::weak_ptr<bg2e::draw::Drawable> drawable;
        size_t group = 0;
        bg2e::draw::Drawable::PreparedGeometry alternate;
        std::vector<std::weak_ptr<bg2e::scene::Node>> children;
    };
    struct Pose {
        std::weak_ptr<bg2e::scene::Node> node;
        std::shared_ptr<bg2e::scene::TransformComponent> transform;
        bool added = false;
        glm::mat4 before{1}, after{1};
    };
    std::weak_ptr<StageScene> _stage;
    std::function<void()> _stopProducers;
    std::function<bool()> _sourceValid;
    std::vector<Group> _groups;
    std::vector<Target> _targets;
    std::map<bg2e::scene::Node*, Pose> _poses;
    Operation _operation = Operation::Center;
    bool _replacement = false;
    bool _effective = false;
    bool _captured = false;
    bool _applied = false;
    bg2e::app::CommandInfo _info;

    void captureTargets(const std::shared_ptr<StageScene>& stage,
        const std::vector<bg2e::manipulation::SelectionItem>& targets);
    void planSelectedNodes(const std::shared_ptr<StageScene>& stage,
        const std::vector<std::weak_ptr<bg2e::scene::Node>>& nodes);
    const char* planBake(const std::shared_ptr<bg2e::scene::Node>& node,
        const bg2e::draw::Drawable& drawable, Target& target, Group& group);
    Pose& pose(const std::shared_ptr<bg2e::scene::Node>& node);
    void prepareInitial();
    bg2e::app::CommandResult publishPoses(bool forward) noexcept;
    void validate() const;
    bg2e::app::CommandResult apply(bool forward, bool initial) noexcept;
};

class TransformGeometry final : public GeometryEdit {
  public:
    TransformGeometry(const std::shared_ptr<StageScene>& stage,
        const std::vector<std::weak_ptr<bg2e::scene::Node>>& nodes, Operation operation, std::function<void()> stopProducers = {});
};

// Prepared CPU result adapter for information-losing edits. It retains old/new
// data; vertex/index counts may change, but submesh count/identity stays fixed.
// Import/UV2 producers opt in separately; generating their results stays outside.
class ReplaceGeometry final : public GeometryEdit {
  public:
    ReplaceGeometry(const std::shared_ptr<StageScene>& stage,
        const bg2e::manipulation::SelectionItem& target, const bg2e::draw::Drawable::Mesh& prepared, std::function<void()> stopProducers = {}, std::function<bool()> sourceValid = {});
};

}
