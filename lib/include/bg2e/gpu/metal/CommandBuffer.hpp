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

#pragma once

#include <bg2e/gpu/detail/DeepDebug.hpp>
#include <bg2e/gpu/CommandBuffer.hpp>
#include <bg2e/gpu/metal/common.hpp>
#include <bg2e/gpu/detail/SubmissionState.hpp>
#include <memory>
#include <stdexcept>

namespace bg2e {
namespace gpu {

class CubeMap;

namespace metal {

class Device;
class Queue;
class SurfaceFrame;
class GraphicsPipeline;
class ComputePipeline;
class PipelineLayout;

class CommandBuffer : public gpu::CommandBuffer {
  public:
    CommandBuffer() = default;
#if BG2E_IS_MAC
    CommandBuffer(metal::Device* device, MTL::CommandBuffer* cmd);
#endif
    ~CommandBuffer() override;

    CommandBuffer(const CommandBuffer&) = delete;
    CommandBuffer& operator=(const CommandBuffer&) = delete;

    void begin() override;
    void end() override;
    void timingIntervalMarker(uint32_t index, bool end) noexcept override;

    SubmissionTimingStatus requestSubmissionTiming(const SubmissionTimingRequest& request) noexcept override;
    void transition(gpu::Image* image, ImageLayout newLayout) override;
    void transition(gpu::Image* image, ImageLayout newLayout, const ImageSubresourceRange& range) override;
    void copyImage(const ImageView& source, const ImageView& destination) override;
    void generateMipmaps(gpu::Image* image, ImageLayout finalLayout = ImageLayout::ShaderReadOnly) override;
    void beginRendering(const RenderingDescription& description) override;
    void beginRendering(gpu::SurfaceFrame* frame) override;
    void beginRendering(gpu::Image* colorImage, uint32_t mipLevel = 0) override;
    void beginRendering(gpu::Image* colorImage, gpu::Image* depthImage, uint32_t mipLevel = 0) override;
    void beginRendering(gpu::CubeMap* cubemap, CubemapFace face, uint32_t mipLevel = 0) override;
    void endRendering() override;
    void beginCompute() override;
    void endCompute() override;
    void clearColor(uint32_t attachmentIndex, const gpu::Color& color) override;
    void clearDepth(float depth) override;
    void bindPipeline(gpu::GraphicsPipeline* pipeline) override;
    void draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) override;
    void bindPipeline(gpu::ComputePipeline* pipeline) override;
    void dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) override;
    void pushConstants(ShaderStage stage, uint32_t offset, uint32_t size, const void* data) override;
    void bindResourceSet(gpu::GraphicsPipeline* pipeline, uint32_t setIndex, gpu::ResourceSet* set) override;
    void bindResourceSet(gpu::ComputePipeline* pipeline, uint32_t setIndex, gpu::ResourceSet* set) override;
    void bindVertexBuffer(uint32_t binding, gpu::Buffer* buffer, uint64_t offset) override;
    void bindIndexBuffer(gpu::Buffer* buffer, uint64_t offset) override;
    void drawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex,
                     int32_t vertexOffset, uint32_t firstInstance) override;
    void copyImage(gpu::Image* src, gpu::Image* dst) override;
    // TODO: function not fully tested
    void blitImage(gpu::Image* src, gpu::Image* dst) override;
    void buildRayTracingMesh(gpu::RayTracingMesh* mesh) override;
    void buildRayTracingScene(gpu::RayTracingScene* scene) override;
    void bindPipeline(gpu::RayTracingPipeline* pipeline) override;
    void bindResourceSet(gpu::RayTracingPipeline* pipeline, uint32_t setIndex, gpu::ResourceSet* set) override;
    void traceRays(uint32_t width, uint32_t height, uint32_t depth) override;
    bool hasActiveScope() const override;
    bool isValid() const override;

#if BG2E_IS_MAC
    MTL::CommandBuffer* handle() const
    {
        return _cmd;
    }
    // Borrowed native objects; valid only inside the active rendering scope.
    MTL::RenderPassDescriptor* renderPassDescriptor() const;
    MTL::RenderCommandEncoder* materializeRenderEncoder();
#endif

  private:
    detail::DiagnosticIdentity _diagnosticIdentity;
    uint64_t _diagnosticDraws = 0, _diagnosticDispatches = 0, _diagnosticCopies = 0;
    uint64_t _diagnosticSurface = 0, _diagnosticFrame = 0;
    uint32_t _diagnosticSlot = 0;

    friend struct GuiAtlasCopy;
    friend class Device;
    friend class WindowSurface;
    friend class OffscreenSurface;
    void associateFrame(std::shared_ptr<gpu::SurfaceFrame> frame)
    {
        _submissionFrame = std::move(frame);
    }
    void waitForCompletion()
    {
        if (!_completion)
        {
            throw std::logic_error("Command buffer has not been submitted");
        }
        _completion->wait();
    }

    friend class Queue;
    friend class MetalFXBridge;
    std::shared_ptr<detail::CompletionRecord> _completion;
    std::shared_ptr<gpu::SurfaceFrame> _submissionFrame;
    bool _executable = false;
    std::optional<RenderingDescription> _attachmentRendering;
    Size2D _attachmentExtent;

#if BG2E_IS_MAC
    void ensureRenderEncoder();

    uint32_t timingEncoderSamples() noexcept;
    void attachRenderTiming() noexcept;
    void omitBlitTiming() noexcept;
    MTL::ComputeCommandEncoder* createComputeEncoder();

    metal::Device* _device = nullptr;
    MTL::CommandBuffer* _cmd = nullptr;
    bool _submitted = false;
    MTL::RenderPassDescriptor* _passDesc = nullptr;
    MTL::RenderCommandEncoder* _encoder = nullptr;
    MTL::ComputeCommandEncoder* _computeEncoder = nullptr;
    metal::SurfaceFrame* _renderFrame = nullptr;
    bool _recording = false;
    metal::GraphicsPipeline* _boundPipeline = nullptr;
    metal::ComputePipeline* _boundComputePipeline = nullptr;
    gpu::RayTracingPipeline* _boundRayTracingPipeline = nullptr;
    metal::PipelineLayout* _boundLayout = nullptr;

    MTL::Buffer* _boundIndexBuffer = nullptr;
    NS::UInteger _boundIndexBufferOffset = 0;

    gpu::Image* _renderColorImage = nullptr;
    gpu::Image* _renderDepthImage = nullptr;

    gpu::CubeMap* _renderCubeMap = nullptr;
    uint32_t _renderCubeFace = 0;
    uint32_t _renderCubeMipLevel = 0;
    bool _renderingCubeMap = false;
#endif
};

}
}
}
