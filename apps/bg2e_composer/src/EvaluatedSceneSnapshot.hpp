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

#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/Node.hpp>
#include <unordered_map>
#include <vector>

namespace bg2e_composer {

class EvaluatedSceneSnapshot {
  public:
    explicit EvaluatedSceneSnapshot(std::shared_ptr<bg2e::scene::Node> source, bool simulation = false);

    bool advance();

    std::shared_ptr<bg2e::scene::Scene> scene;
    std::unordered_map<bg2e::scene::Node*, std::shared_ptr<bg2e::scene::Node>> nodes;
    std::string warnings;

  private:
    using Node = std::shared_ptr<bg2e::scene::Node>;
    Node sourceRoot;
    bool _simulation;
    std::vector<std::pair<Node, Node>> pending;
};

}
