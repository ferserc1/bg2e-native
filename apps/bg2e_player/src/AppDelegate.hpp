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

#include <bg2e/draw/DefaultRenderLoopDelegate.hpp>
#include <bg2e/physics/SimulationDelegate.hpp>
#include <bg2e/scene/Scene.hpp>

namespace bg2e_player {

class AppDelegate final : public bg2e::draw::DefaultRenderLoopDelegate,
                          public std::enable_shared_from_this<AppDelegate> {
public:
    explicit AppDelegate(std::shared_ptr<bg2e::physics::SimulationDelegate> simulation);

    void initScene() override;
    void prepareFrame() override;

private:
    bg2e::scene::SceneOpenResult requestScene(const std::shared_ptr<bg2e::scene::Scene>& source,
        const std::string& name);
    void beginLoad(const std::filesystem::path& target);
    void unloadScene();

    std::filesystem::path _document;
    bool _transitionPending = false;
    std::shared_ptr<bg2e::physics::SimulationDelegate> _playback;
};

}
