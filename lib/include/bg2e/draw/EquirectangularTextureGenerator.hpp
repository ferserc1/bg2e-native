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
#include <bg2e/gpu/CubeMap.hpp>
#include <optional>
#include <functional>

namespace bg2e::gpu { class CommandBuffer; }

namespace bg2e::draw {

class BG2E_API EquirectangularTextureGenerator {
  public:
    // Record a horizontal band into a target of the requested output format.
    // The cube and the returned recorder must outlive all recorded submissions.
    using RecordBand = std::function<void(gpu::CommandBuffer&, gpu::Image&, uint32_t firstRow)>;
    static RecordBand prepare(Engine& engine, gpu::CubeMap& cube, gpu::PixelFormat output,
        float exposureEV, std::optional<gpu::CubemapFace> face);

    // A selected face produces a square image. Otherwise generate a 2:1 panorama.
    static std::shared_ptr<gpu::Image> generate(Engine& engine, gpu::CubeMap& cube,
        gpu::PixelFormat output = gpu::PixelFormat::R32G32B32A32_SFLOAT, float exposureEV = 0,
        std::optional<gpu::CubemapFace> face = {});
};

}
