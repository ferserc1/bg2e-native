/*
 *    business grade graphic engine (bg2e engine)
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

// Based on "Edge-Avoiding À-Trous Wavelet Transform for fast Global
// Illumination Filtering" (HPG 2010) by Holger Dammertz, Daniel Sewtz,
// Johannes Hanika, and Hendrik P.A. Lensch.
// Filters only linear indirect GI using camera depth or chart-isolated UV
// surface positions as geometric guides, without receiver albedo.

#include "GIAtrousFilter.hpp"

#include <bg2e/gpu/ShaderLib.hpp>
#include <bg2e/gpu/ComputePipeline.hpp>
#include <stdexcept>
#include <utility>

namespace bg2e::draw::pipeline {
namespace {
struct alignas(16) AtrousUniforms {
    glm::mat4 inverseViewProjection;
    glm::uvec4 extent;
    glm::uvec4 parameters;
};
static_assert(sizeof(AtrousUniforms) == 96);
}

GIAtrousFilter::GIAtrousFilter(gpu::Device& device, gpu::BackendType backend,
    const std::filesystem::path& shaderRoot, Profile profile)
    : _profile(profile), _pool(device)
{
    const bool atlas = profile == Profile::Atlas;
    const auto stage = gpu::ShaderStage::Compute;
    gpu::PipelineLayoutDescription description;
    description.debugName = atlas ? "lightmap-gi-atrous-layout" : "camera-gi-atrous-layout";
    description.resourceBindings = {
        {0,{0,1},gpu::ResourceType::UniformBuffer,stage},
        {0,{1,0},gpu::ResourceType::Sampler,stage},
        {0,{2,0},gpu::ResourceType::SampledImage,stage},
        {0,{3,1},gpu::ResourceType::SampledImage,stage},
        {0,{4,2},gpu::ResourceType::SampledImage,stage},
        {0,{5,3},gpu::ResourceType::StorageImage,stage}
    };
    if (atlas)
    {
        description.resourceBindings.push_back({0,{6,4},gpu::ResourceType::SampledImage,stage});
    }
    _layout = device.createPipelineLayout(description);
    gpu::SamplerDescription sampler;
    sampler.debugName = atlas ? "lightmap-gi-atrous-nearest-sampler" : "camera-gi-atrous-nearest-sampler";
    sampler.minFilter = sampler.magFilter = gpu::Filter::Nearest;
    _nearest = device.createSampler(sampler);
    gpu::ShaderLib library(shaderRoot, backend);
    _shader = library.compute(atlas ? "bake/composition/atrous" : "draw/gi_denoise/atrous", &device);
    _pipeline = device.createComputePipeline({_shader.get(), _layout.get(),
        atlas ? "lightmap-gi-atrous-pipeline" : "camera-gi-atrous-pipeline"});
}

void GIAtrousFilter::collect()
{
    _pool.collect();
}

void GIAtrousFilter::record(gpu::CommandBuffer& command, Invocation& invocation, gpu::Image& signal,
    gpu::Image& normal, gpu::Image& depthOrPosition, const glm::mat4& inverseViewProjection,
    gpu::Image* charts)
{
    const bool atlas = _profile == Profile::Atlas;
    if (command.hasActiveScope() || atlas != (charts != nullptr) || invocation.scratch)
    {
        throw std::logic_error("GI À-Trous requires matching guides and a fresh invocation outside command scopes");
    }
    gpu::ImageDescription description;
    description.debugName = atlas ? "lightmap-gi-atrous-scratch" : "camera-gi-atrous-scratch";
    description.size = signal.size();
    description.format = signal.pixelFormat();
    description.usage = gpu::ImageUsage::Sampled | gpu::ImageUsage::Storage;
    invocation.scratch = _pool.image(command, description);
    auto* input = &signal;
    auto* output = invocation.scratch.get();
    command.transition(&normal, gpu::ImageLayout::ShaderReadOnly);
    command.transition(&depthOrPosition, gpu::ImageLayout::ShaderReadOnly);
    if (charts)
    {
        command.transition(charts, gpu::ImageLayout::ShaderReadOnly);
    }
    for (uint32_t iteration = 0; iteration < invocation.passes.size(); ++iteration)
    {
        const AtrousUniforms data{inverseViewProjection,
            {normal.width(), normal.height(), signal.width(), signal.height()}, {1u << iteration, 0, 0, 0}};
        auto& bindings = invocation.passes[iteration];
        bindings = _pool.bindings(command, _layout, 0, sizeof(data));
        bindings->writeUniforms(&data, sizeof(data));
        bindings->setUniformBuffer({0,1}, bindings->uniforms().get());
        bindings->setSampler({1,0}, _nearest.get());
        bindings->setSampledImage({2,0}, input);
        bindings->setSampledImage({3,1}, &normal);
        bindings->setSampledImage({4,2}, &depthOrPosition);
        bindings->setStorageImage({5,3}, output);
        if (charts)
        {
            bindings->setSampledImage({6,4}, charts);
        }
        bindings->update();
        command.transition(input, gpu::ImageLayout::ShaderReadOnly);
        command.transition(output, gpu::ImageLayout::General);
        command.beginCompute();
        command.bindPipeline(_pipeline.get());
        command.bindResourceSet(_pipeline.get(), 0, bindings->resources().get());
        command.dispatch((signal.width()+15)/16, (signal.height()+15)/16, 1);
        command.endCompute();
        command.transition(output, gpu::ImageLayout::ShaderReadOnly);
        std::swap(input, output);
    }
}
}
