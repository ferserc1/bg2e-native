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

#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/json/JsonNode.hpp>

namespace bg2e::utils {

struct OffscreenCaptureLens {
    float nearPlane;
    float farPlane;
    float verticalFovRadians;
};

struct OffscreenCaptureRequest {
    // Prepared capture subtree. The renderer runs its normal scene updates.
    std::shared_ptr<scene::Node> scene;
    glm::mat4 view;
    glm::mat4 projection;
    gpu::Size2D size;
    uint32_t frames;
    std::shared_ptr<const draw::environment::EnvironmentResources> environment;
    std::optional<gpu::Color> flatBackground;
    std::shared_ptr<const json::JsonNode> graphicsSettings;
    std::optional<OffscreenCaptureLens> lens;
};

// Reuses the active device and retains its own renderer and output image.
// Call at a synchronized renderer update boundary, before recording a frame.
class BG2E_API OffscreenCapture {
  public:
    explicit OffscreenCapture(draw::Engine& engine);
    ~OffscreenCapture();
    OffscreenCapture(const OffscreenCapture&) = delete;
    OffscreenCapture& operator=(const OffscreenCapture&) = delete;

    // Returns tightly packed, top-to-bottom RGBA8 pixels after all samples complete.
    std::vector<uint8_t> capture(const OffscreenCaptureRequest& request);

  private:
    draw::Engine& _engine;
    std::unique_ptr<draw::RendererDeferred> _renderer;
    std::shared_ptr<gpu::Image> _output;
    std::string _settingsSnapshot;
    uint64_t _nextFrameNumber = 0;
};

}
