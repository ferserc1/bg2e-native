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

#include <bg2e/manipulation/GizmoAndSelectionRenderer.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/gpu/ResourceSet.hpp>
#include <bg2e/gpu/ShaderLib.hpp>
#include "PickDraw.hpp"
#include <algorithm>

namespace bg2e::manipulation {

namespace {

struct OutlinePush {
    glm::vec4 color;
    glm::ivec4 thickness;
};
static_assert(sizeof(OutlinePush) == 32);

}

void GizmoAndSelectionRenderer::setOutlineThickness(int pixels)
{
    _outlineThickness = std::clamp(pixels, 1, 8);
}

void GizmoAndSelectionRenderer::prepareOutline()
{
    auto resources = std::make_shared<OutlineResources>();
    auto* device = _drawEngine->device();
    const auto& root = _graphics->settings().shaderRoot;
    gpu::ShaderLib shaders(root.empty() ? base::PlatformTools::shaderPath() : root, _drawEngine->backendType());
    resources->shaders = {
        shaders.vertex("draw/picking/picking", device),
        shaders.fragment("draw/picking/picking", device),
        shaders.vertex("draw/raster/fullscreen", device),
        shaders.fragment("draw/selection_highlight/outline", device)
    };

    gpu::PipelineLayoutDescription pickLayout;
    pickLayout.debugName = "selection-outline-pick-layout";
    pickLayout.pushConstants.push_back({0, sizeof(detail::PickPush), gpu::ShaderStage::Vertex});
    resources->pickLayout = device->createPipelineLayout(pickLayout);

    auto pick = detail::pickPipelineDescription();
    pick.debugName = "selection-outline-pick-pipeline";
    pick.layout = resources->pickLayout.get();
    pick.vertexShader = resources->shaders[0].get();
    pick.fragmentShader = resources->shaders[1].get();
    resources->pick = device->createGraphicsPipeline(pick);
    pick.debugName = "selection-outline-double-sided-pick-pipeline";
    pick.cullMode = gpu::CullMode::None;
    resources->pickDoubleSided = device->createGraphicsPipeline(pick);

    gpu::PipelineLayoutDescription compositeLayout;
    compositeLayout.debugName = "selection-outline-composite-layout";
    compositeLayout.resourceBindings.push_back({0, {0, 0}, gpu::ResourceType::SampledImage, gpu::ShaderStage::Fragment});
    compositeLayout.pushConstants.push_back({0, sizeof(OutlinePush), gpu::ShaderStage::Fragment});
    resources->compositeLayout = device->createPipelineLayout(compositeLayout);

    gpu::GraphicsPipelineDescription composite;
    composite.debugName = "selection-outline-composite-pipeline";
    composite.layout = resources->compositeLayout.get();
    composite.vertexShader = resources->shaders[2].get();
    composite.fragmentShader = resources->shaders[3].get();
    composite.cullMode = gpu::CullMode::None;
    composite.depthState = gpu::DepthState{false, false, gpu::CompareOperation::Always};
    gpu::BlendState blend;
    blend.enabled = true;
    blend.sourceColor = gpu::BlendFactor::SourceAlpha;
    blend.destinationColor = gpu::BlendFactor::OneMinusSourceAlpha;
    blend.sourceAlpha = gpu::BlendFactor::One;
    blend.destinationAlpha = gpu::BlendFactor::OneMinusSourceAlpha;
    composite.colorAttachments.push_back({_configuration.colorFormat, blend});
    resources->composite = device->createGraphicsPipeline(composite);

    resources->targets.resize(_configuration.frameSlots);
    for (uint32_t slot = 0; slot < _configuration.frameSlots; ++slot)
    {
        auto& target = resources->targets[slot];
        const auto name = "selection-outline-slot-" + std::to_string(slot);
        gpu::ImageDescription image;
        image.size = _configuration.extent;
        image.debugName = name + "-ids";
        image.format = gpu::PixelFormat::R8G8B8A8_UNORM;
        image.usage = gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::Sampled;
        target.ids = device->createImage(image);
        image.debugName = name + "-depth";
        image.format = gpu::PixelFormat::D32_SFLOAT;
        image.usage = gpu::ImageUsage::DepthStencil;
        target.depth = device->createImage(image);
        target.bindings = device->createResourceSet(resources->compositeLayout.get(), 0, name + "-bindings");
        target.bindings->setSampledImage({0, 0}, target.ids.get());
        target.bindings->update();
    }
    _outline = std::move(resources);
}

void GizmoAndSelectionRenderer::recordOutline(const draw::pipeline::OverlayContext& context,
    const std::vector<OutlineDraw>& draws)
{
    const auto& frame = context.frame;
    auto& command = frame.commandBuffer;
    const auto& target = _outline->targets[frame.frameSlot];
    command.transition(target.ids.get(), gpu::ImageLayout::ColorAttachment);
    command.transition(target.depth.get(), gpu::ImageLayout::DepthAttachment);
    gpu::RenderingDescription mask;
    mask.colors.push_back({.image = target.ids.get(), .load = gpu::AttachmentLoadOperation::Clear,
        .clear = {.floatingPoint = {0, 0, 0, 0}}});
    mask.depth = gpu::DepthAttachmentDescription{.image = target.depth.get(),
        .load = gpu::AttachmentLoadOperation::Clear, .store = gpu::AttachmentStoreOperation::DontCare};
    command.beginRendering(mask);
    const auto viewProjection = context.projection * context.view;
    for (const auto& draw : draws)
    {
        command.bindPipeline(draw.doubleSided ? _outline->pickDoubleSided.get() : _outline->pick.get());
        detail::drawPickMesh(command, *draw.mesh, draw.submesh, viewProjection * draw.world, draw.pickId);
    }
    command.endRendering();
    command.transition(target.ids.get(), gpu::ImageLayout::ShaderReadOnly);

    command.transition(&frame.colorTarget, gpu::ImageLayout::ShaderReadOnly);
    command.transition(&frame.colorTarget, gpu::ImageLayout::ColorAttachment);
    gpu::RenderingDescription composite;
    composite.colors.push_back({.image = &frame.colorTarget, .load = gpu::AttachmentLoadOperation::Load});
    command.beginRendering(composite);
    command.bindPipeline(_outline->composite.get());
    command.bindResourceSet(_outline->composite.get(), 0, target.bindings.get());
    const OutlinePush push{_outlineColor, {_outlineThickness, 0, 0, 0}};
    command.pushConstants(gpu::ShaderStage::Fragment, 0, sizeof(push), &push);
    command.draw(3);
    command.endRendering();
    command.transition(&frame.colorTarget, gpu::ImageLayout::ShaderReadOnly);
}

}
