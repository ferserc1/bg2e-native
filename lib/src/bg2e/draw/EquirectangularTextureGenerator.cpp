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

#include <bg2e/draw/EquirectangularTextureGenerator.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/draw/pipeline/FullscreenPass.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/gpu/ShaderLib.hpp>
#include <cmath>

namespace bg2e::draw {

std::shared_ptr<gpu::Image> EquirectangularTextureGenerator::generate(Engine& engine,
    gpu::CubeMap& cube, gpu::PixelFormat output, float exposureEV, std::optional<gpu::CubemapFace> face)
{
    auto record = prepare(engine, cube, output, exposureEV, face);
    const auto n = cube.size();
    const gpu::Size2D size = face ? gpu::Size2D{n,n} : gpu::Size2D{4*n,2*n};
    auto image = engine.device()->createImage({.size = size, .format = output,
        .usage = gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::Sampled | gpu::ImageUsage::TransferSrc,
        .debugName = face ? "capture-face-" + std::to_string(uint32_t(*face)) : "capture-panorama"});
    engine.device()->immediateSubmit([&](gpu::CommandBuffer* cmd)
    {
        record(*cmd, *image, 0);
    });
    return image;
}

EquirectangularTextureGenerator::RecordBand EquirectangularTextureGenerator::prepare(Engine& engine,
    gpu::CubeMap& cube, gpu::PixelFormat output, float exposureEV, std::optional<gpu::CubemapFace> face)
{
    const bool sdr = output == gpu::PixelFormat::R8G8B8A8_UNORM;
    if ((!sdr && output != gpu::PixelFormat::R32G32B32A32_SFLOAT) || !std::isfinite(exposureEV) ||
        (face && uint32_t(*face) >= 6) || !cube.isValid() || cube.device() != engine.device())
    {
        throw std::invalid_argument("Invalid capture conversion parameters");
    }
    const auto n = cube.size();
    const gpu::Size2D size = face ? gpu::Size2D{n,n} : gpu::Size2D{4*n,2*n};
    struct Parameters {
        float width, height, exposure;
        int32_t face, sdr;
        uint32_t firstRow;
    } params{float(size.width), float(size.height), exposureEV, face ? int32_t(*face) : -1, int32_t(sdr), 0};
    gpu::PipelineLayoutDescription layout;
    layout.debugName = "capture-conversion-layout";
    layout.resourceBindings = {{0,{0,0},gpu::ResourceType::SampledImage,gpu::ShaderStage::Fragment,1},
        {0,{1,0},gpu::ResourceType::Sampler,gpu::ShaderStage::Fragment,1}};
    layout.pushConstants.push_back({0,sizeof(params),gpu::ShaderStage::Fragment});
    auto nativeLayout = engine.device()->createPipelineLayout(layout);
    gpu::ShaderLib shaders(base::PlatformTools::shaderPath(), engine.backendType());
    auto vertex = shaders.vertex("draw/environment/fullscreen", engine.device());
    auto fragment = shaders.fragment("draw/environment/capture", engine.device());
    gpu::GraphicsPipelineDescription pipelineInfo;
    pipelineInfo.debugName = "capture-conversion-pipeline";
    pipelineInfo.layout = nativeLayout.get();
    pipelineInfo.vertexShader = vertex.get();
    pipelineInfo.fragmentShader = fragment.get();
    pipelineInfo.colorFormat = output;
    pipelineInfo.cullMode = gpu::CullMode::None;
    pipelineInfo.depthState = gpu::DepthState{false, false, gpu::CompareOperation::Always};
    auto pipeline = engine.device()->createGraphicsPipeline(pipelineInfo);
    gpu::SamplerDescription samplerInfo;
    samplerInfo.debugName = "capture-base-level-sampler";
    samplerInfo.maxLod = 0;
    samplerInfo.minFilter = samplerInfo.magFilter = engine.device()->formatCapabilities(cube.pixelFormat()).linearFiltering
        ? gpu::Filter::Linear : gpu::Filter::Nearest;
    samplerInfo.addressModeU = samplerInfo.addressModeV = samplerInfo.addressModeW = gpu::AddressMode::ClampToEdge;
    auto sampler = engine.device()->createSampler(samplerInfo);
    auto bindings = engine.device()->createResourceSet(nativeLayout.get(), 0, "capture-conversion-source");
    bindings->setSampledImage({0,0}, cube.image());
    bindings->setSampler({1,0}, sampler.get());
    bindings->update();
    return [params, size, output, &cube, pipeline, bindings, sampler, nativeLayout, vertex, fragment]
        (gpu::CommandBuffer& cmd, gpu::Image& image, uint32_t firstRow) mutable
    {
        if (image.pixelFormat() != output || image.size().width != size.width ||
            firstRow >= size.height || image.size().height > size.height - firstRow)
        {
            throw std::invalid_argument("Invalid capture conversion band");
        }
        params.firstRow = firstRow;
        cmd.transition(cube.image(), gpu::ImageLayout::ShaderReadOnly);
        cmd.transition(&image, gpu::ImageLayout::ColorAttachment);
        gpu::RenderingDescription rendering;
        rendering.colors.push_back({.image = &image, .load = gpu::AttachmentLoadOperation::DontCare});
        cmd.beginRendering(rendering);
        cmd.bindPipeline(pipeline.get());
        cmd.bindResourceSet(pipeline.get(), 0, bindings.get());
        cmd.pushConstants(gpu::ShaderStage::Fragment, 0, sizeof(params), &params);
        cmd.draw(3);
        cmd.endRendering();
        cmd.transition(&image, gpu::ImageLayout::ShaderReadOnly);
    };
}

}
