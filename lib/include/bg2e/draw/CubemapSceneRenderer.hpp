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
#include <bg2e/draw/pipeline/FullscreenPass.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/gpu/CubeMap.hpp>
#include <bg2e/gpu/Device.hpp>

#include <cmath>
#include <utility>

namespace bg2e::draw {

// Own an independently configured renderer. Each submission completes before slot reuse.
template<class RendererT = RendererDeferred>
class CubemapSceneRenderer {
  public:
    template<class... Args>
    explicit CubemapSceneRenderer(Args&&... args) : renderer(std::forward<Args>(args)...)
    {
    }

    RendererT renderer;

    std::shared_ptr<gpu::CubeMap> capture(Engine& engine, RendererConfiguration config,
        std::shared_ptr<scene::Node> root, glm::vec3 origin, uint32_t size,
        float nearPlane, float farPlane)
    {
        if (!root || !size || !std::isfinite(farPlane) || !(nearPlane > 0 && farPlane > nearPlane))
        {
            throw std::invalid_argument("Invalid cubemap scene, resolution or clipping planes");
        }
        config.internalExtent = config.outputExtent = {size, size};
        auto* device = engine.device();
        auto cube = device->createCubeMap({.size = size, .debugName = "scene-capture-radiance"});
        auto target = device->createImage({.size = config.outputExtent, .format = config.outputFormat,
            .usage = gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::Sampled,
            .debugName = "scene-capture-frame-target"});
        // Cubemap rows run opposite to camera image rows. Flip after rasterization
        // to preserve winding and backface culling in the scene renderer.
        auto faceImage = device->createImage({.size = config.outputExtent,
            .format = cube->pixelFormat(),
            .usage = gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::Sampled | gpu::ImageUsage::TransferSrc,
            .debugName = "scene-capture-oriented-face"});
        gpu::PipelineLayoutDescription layout;
        layout.debugName = "scene-capture-face-layout";
        layout.resourceBindings = {{0,{0,0},gpu::ResourceType::SampledImage,gpu::ShaderStage::Fragment,1},
            {0,{1,0},gpu::ResourceType::Sampler,gpu::ShaderStage::Fragment,1}};
        pipeline::FullscreenPass orient;
        orient.initialize(engine, base::PlatformTools::shaderPath(), "draw/environment/orient_face",
            device->createPipelineLayout(layout), cube->pixelFormat(), 1);
        const glm::vec3 directions[] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        const glm::vec3 up[] = {{0,-1,0},{0,-1,0},{0,0,1},{0,0,-1},{0,-1,0},{0,-1,0}};
        const auto projection = glm::perspective(glm::radians(90.0f), 1.0f, nearPlane, farPlane);
        try
        {
            renderer.initialize(engine, config);
            renderer.attachScene(std::move(root));
            for (uint32_t face = 0; face < 6; ++face)
            {
                renderer.setCamera(glm::lookAt(origin, origin + directions[face], up[face]), projection);
                renderer.invalidateHistories();
                device->immediateSubmit([&](gpu::CommandBuffer* cmd)
                {
                    FrameContext frame{engine, *cmd, *target, config.outputExtent, face, 0, 0, face};
                    renderer.update(frame);
                    auto linear = renderer.recordLinear(frame);
                    orient.draw(frame, *faceImage, {linear.get()}, 0, {});
                    cmd->transition(faceImage.get(), gpu::ImageLayout::TransferSrc);
                    cmd->transition(cube->image(), gpu::ImageLayout::TransferDst);
                    cmd->copyImage({faceImage.get(), {0,1,0,1}}, {cube->image(), {0,1,face,1}});
                    if (face == 5)
                    {
                        cmd->transition(cube->image(), gpu::ImageLayout::ShaderReadOnly);
                    }
                });
            }
        }
        catch (...)
        {
            renderer.cleanup();
            throw;
        }
        renderer.cleanup();
        orient.cleanup();
        return cube;
    }
};

}
