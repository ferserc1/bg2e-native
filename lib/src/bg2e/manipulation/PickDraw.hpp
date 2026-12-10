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

#include <bg2e/draw/Drawable.hpp>
#include <bg2e/gpu/CommandBuffer.hpp>
#include <bg2e/gpu/GraphicsPipeline.hpp>

namespace bg2e::manipulation::detail {

struct PickPush {
    glm::mat4 mvp;
    glm::uvec4 identifier;
};
static_assert(sizeof(PickPush) == 80);

inline gpu::GraphicsPipelineDescription pickPipelineDescription()
{
    gpu::GraphicsPipelineDescription description;
    description.colorFormat = gpu::PixelFormat::R8G8B8A8_UNORM;
    description.depthFormat = gpu::PixelFormat::D32_SFLOAT;
    description.cullMode = gpu::CullMode::Back;
    description.depthState = gpu::DepthState{true, true, gpu::CompareOperation::LessOrEqual};
    description.addVertexBufferDescription(draw::Drawable::DrawMesh::vertexBufferDescription());
    return description;
}

inline void drawPickMesh(gpu::CommandBuffer& command, draw::Drawable::DrawMesh& mesh,
    uint32_t submesh, const glm::mat4& mvp, uint32_t id)
{
    const PickPush push{mvp, {id, 0, 0, 0}};
    command.pushConstants(gpu::ShaderStage::Vertex, 0, sizeof(push), &push);
    command.bindVertexBuffer(0, mesh.vertexBuffer());
    command.bindIndexBuffer(mesh.indexBuffer());
    mesh.drawSubmesh(&command, submesh);
}

}
