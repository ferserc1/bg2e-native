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

#include <bg2e/draw/Engine.hpp>
#include <bg2e/gpu/Image.hpp>
#include <bg2e/math/glm.hpp>
#include <bg2e/ui/LabelGenerator.hpp>

#include <functional>
#include <memory>
#include <span>

namespace bg2e::draw {
class RenderQueue;
struct FrameContext;
}

namespace bg2e::gpu {
class CommandBuffer;
}

namespace bg2e::ui::detail {

// One session per windowed engine. Destroy after submitted work completes,
// before destroying the engine. All operations run on the UI thread.
class BG2E_API TextureUserInterface {
public:
    struct Panel {
        uint64_t id;
        gpu::Image* target;
        std::function<void(LabelGenerator&)> draw;
        float uiScale = 1.0f;
    };

    static TextureUserInterface* forEngine(draw::Engine& engine);

    explicit TextureUserInterface(draw::Engine& engine);
    ~TextureUserInterface();

    TextureUserInterface(const TextureUserInterface&) = delete;
    TextureUserInterface& operator=(const TextureUserInterface&) = delete;

    std::shared_ptr<gpu::Image> createTarget(uint64_t id, gpu::Size2D size) const;

    // Called after the window UI has processed events and before its Render().
    void captureInput();

    void recordScene(const draw::FrameContext& frame, const draw::RenderQueue& queue,
        const glm::mat4& view, const glm::mat4& projection);

    // Record once per scene submission. Callers retain the targets through GPU
    // completion. Omitted panels keep their last output in shader-read layout.
    bool record(gpu::CommandBuffer& command, float delta, std::span<const Panel> panels);

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

}
