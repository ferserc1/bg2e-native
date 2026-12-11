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

#include <bg2e/common.hpp>
#include <bg2e/math/glm.hpp>

#include <memory>
#include <optional>

namespace bg2e::ui {

struct IconRenderOptions {
    uint32_t frames;
    bool bestView;
    std::optional<glm::vec4> flatBackground;
};

class BG2E_API IconCaptureWidget {
  public:
    IconCaptureWidget();
    ~IconCaptureWidget();

    uint32_t drawSizeSelector();
    IconRenderOptions drawRenderOptions(bool allowBestView, bool allowFlatBackground);
    void beginRegion();
    bool selectingRegion() const;
    void cancelRegion();

    // Bounds are logical coordinates in the application's main viewport.
    // The returned rectangle is normalized to the whole rendered viewport.
    std::optional<glm::vec4> drawRegion(float left, float top, float right, float bottom);

  private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

}
