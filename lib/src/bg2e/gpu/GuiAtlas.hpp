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

#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/gpu/CommandBuffer.hpp>
#include <bg2e/gpu/Image.hpp>

namespace bg2e::gpu {

// Exact copy from a GUI atlas tile to mip zero. The caller owns both barriers.
inline bool validGuiTile(const gpu::Image& atlas, const gpu::Image& target, uint32_t x, uint32_t y)
{
    return atlas.device() == target.device() && atlas.pixelFormat() == target.pixelFormat() &&
        atlas.currentLayout() == ImageLayout::TransferSrc && target.currentLayout() == ImageLayout::TransferDst &&
        x <= atlas.width() && target.width() <= atlas.width() - x &&
        y <= atlas.height() && target.height() <= atlas.height() - y;
}

namespace vk {
struct GuiAtlasCopy {
    static bool record(gpu::CommandBuffer& command, gpu::Image& atlas, gpu::Image& target, uint32_t x, uint32_t y);
};
}

#ifdef BG2E_IS_MAC
namespace metal {
struct GuiAtlasCopy {
    static bool record(gpu::CommandBuffer& command, gpu::Image& atlas, gpu::Image& target, uint32_t x, uint32_t y);
};
}
#endif

}
