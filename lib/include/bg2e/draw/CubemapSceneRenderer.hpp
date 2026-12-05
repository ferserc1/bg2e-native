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
        std::shared_ptr<gpu::CubeMap> result;
        try
        {
            result = prepare(engine, std::move(config), std::move(root), origin, size, nearPlane, farPlane);
            for (uint32_t face = 0; face < 6; ++face)
            {
                engine.device()->immediateSubmit([&](gpu::CommandBuffer* cmd)
                {
                    recordFace(*cmd, face);
                });
            }
        }
        catch (...)
        {
            finish();
            throw;
        }
        finish();
        return result;
    }

    // Keep this renderer and its targets alive until the last recorded face completes.
    std::shared_ptr<gpu::CubeMap> prepare(Engine& engine, RendererConfiguration config,
        std::shared_ptr<scene::Node> root, glm::vec3 origin, uint32_t size,
        float nearPlane, float farPlane)
    {
        if (!root || !size || !std::isfinite(farPlane) || !(nearPlane > 0 && farPlane > nearPlane))
        {
            throw std::invalid_argument("Invalid cubemap scene, resolution or clipping planes");
        }
        config.internalExtent = config.outputExtent = {size, size};
        auto* device = engine.device();
        _cube = device->createCubeMap({.size = size, .debugName = "scene-capture-radiance"});
        _target = device->createImage({.size = config.outputExtent, .format = config.outputFormat,
            .usage = gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::Sampled,
            .debugName = "scene-capture-frame-target"});
        // Cubemap rows run opposite to camera image rows. Flip after rasterization
        // to preserve winding and backface culling in the scene renderer.
        _faceImage = device->createImage({.size = config.outputExtent,
            .format = _cube->pixelFormat(),
            .usage = gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::Sampled | gpu::ImageUsage::TransferSrc,
            .debugName = "scene-capture-oriented-face"});
        gpu::PipelineLayoutDescription layout;
        layout.debugName = "scene-capture-face-layout";
        layout.resourceBindings = {{0,{0,0},gpu::ResourceType::SampledImage,gpu::ShaderStage::Fragment,1},
            {0,{1,0},gpu::ResourceType::Sampler,gpu::ShaderStage::Fragment,1}};
        _orient.initialize(engine, base::PlatformTools::shaderPath(), "draw/environment/orient_face",
            device->createPipelineLayout(layout), _cube->pixelFormat(), 1);
        _engine = &engine;
        _origin = origin;
        _projection = glm::perspective(glm::radians(90.0f), 1.0f, nearPlane, farPlane);
        renderer.initialize(engine, config);
        renderer.attachScene(std::move(root));
        return _cube;
    }

    void recordFace(gpu::CommandBuffer& cmd, uint32_t face)
    {
        if (!_engine || face >= 6)
        {
            throw std::logic_error("Invalid cubemap face recording");
        }
        const glm::vec3 directions[] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        const glm::vec3 up[] = {{0,-1,0},{0,-1,0},{0,0,1},{0,0,-1},{0,-1,0},{0,-1,0}};
        renderer.setCamera(glm::lookAt(_origin, _origin + directions[face], up[face]), _projection);
        renderer.invalidateHistories();
        FrameContext frame{*_engine, cmd, *_target, _target->size(), face, 0, 0, face};
        renderer.update(frame);
        auto linear = renderer.recordLinear(frame);
        _orient.draw(frame, *_faceImage, {linear.get()}, 0, {});
        cmd.transition(_faceImage.get(), gpu::ImageLayout::TransferSrc);
        cmd.transition(_cube->image(), gpu::ImageLayout::TransferDst);
        cmd.copyImage({_faceImage.get(), {0,1,0,1}}, {_cube->image(), {0,1,face,1}});
        if (face == 5)
        {
            cmd.transition(_cube->image(), gpu::ImageLayout::ShaderReadOnly);
        }
    }

    void finish()
    {
        renderer.cleanup();
        _orient.cleanup();
        _target.reset();
        _faceImage.reset();
        _cube.reset();
        _engine = nullptr;
    }

  private:
    Engine* _engine = nullptr;
    glm::vec3 _origin{};
    glm::mat4 _projection{1.0f};
    std::shared_ptr<gpu::CubeMap> _cube;
    std::shared_ptr<gpu::Image> _target, _faceImage;
    pipeline::FullscreenPass _orient;
};

}
