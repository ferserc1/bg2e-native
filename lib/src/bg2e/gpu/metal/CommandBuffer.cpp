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

#include <bg2e/gpu/metal/CommandBuffer.hpp>
#include <bg2e/base/CpuProfile.hpp>
#include <bg2e/gpu/metal/Buffer.hpp>
#include <bg2e/gpu/metal/Device.hpp>
#include <bg2e/gpu/metal/GraphicsPipeline.hpp>
#include <bg2e/gpu/metal/ComputePipeline.hpp>
#include <bg2e/gpu/metal/PipelineLayout.hpp>
#include <bg2e/gpu/metal/RayTracingPipeline.hpp>
#include <bg2e/gpu/metal/ResourceSet.hpp>
#include <bg2e/gpu/metal/RayTracingMesh.hpp>
#include <bg2e/gpu/metal/RayTracingScene.hpp>
#include <bg2e/gpu/metal/Image.hpp>
#include <bg2e/gpu/metal/SurfaceFrame.hpp>
#include <bg2e/gpu/CubeMap.hpp>
#include <bg2e/gpu/Image.hpp>
#include <bg2e/gpu/SurfaceFrame.hpp>
#include "../GuiAtlas.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#if BG2E_IS_MAC
#include <objc/runtime.h>
#include <objc/message.h>
#include <mach/mach_time.h>
#endif

namespace bg2e {
namespace gpu {
namespace metal {

#if BG2E_IS_MAC

namespace {
// One buffer per measured command, retained by its ticket until completion.
// Samples belong to natural encoders; no encoder is created just for timing.
struct PassCounters {
    static constexpr uint32_t maximumSamples = 256;
    MTL::CounterSampleBuffer* buffer = nullptr;
    MTL::Device* device = nullptr;
    MTL::Timestamp cpu = 0, gpu = 0;
    uint32_t used = 0;
    std::array<uint32_t, SubmissionTimingResult::maximumIntervals> first{}, last{};

    ~PassCounters()
    {
        if (buffer)
        {
            buffer->release();
        }
    }

    void resolve(SubmissionTimingResult& sample) noexcept
    {
        if (!buffer)
        {
            return;
        }
        MTL::Timestamp cpuEnd = 0, gpuEnd = 0;
        device->sampleTimestamps(&cpuEnd, &gpuEnd);
        mach_timebase_info_data_t timebase{};
        mach_timebase_info(&timebase);
        // Apple's paired CPU/GPU samples establish a local affine mapping.
        // Only duration differences are converted; never mix with steady_clock.
        const bool calibrated = cpuEnd > cpu && gpuEnd > gpu && timebase.denom;
        const long double nsPerTick = calibrated ?
            (static_cast<long double>(cpuEnd - cpu) / (gpuEnd - gpu)) * timebase.numer / timebase.denom : 0;
        auto* data = used ? buffer->resolveCounterRange(NS::Range::Make(0, used)) : nullptr;
        // This metal-cpp version omits NSData's immutable bytes accessor.
        // Resolve data is read-only; mutableBytes is not valid for all NSData objects.
        const auto readBytes = reinterpret_cast<const void* (*)(id, SEL)>(objc_msgSend);
        const auto* values = data && data->length() >= used * sizeof(MTL::CounterResultTimestamp) ?
            static_cast<const MTL::CounterResultTimestamp*>(readBytes(reinterpret_cast<id>(data), sel_registerName("bytes"))) : nullptr;
        for (uint32_t i = 0; i < sample.intervalCount; ++i)
        {
            auto& interval = sample.intervals[i];
            if (!interval.ended || interval.status != SubmissionTimingStatus::Pending)
            {
                continue;
            }
            interval.status = SubmissionTimingStatus::Unavailable;
            if (!values || !calibrated || !first[i] || !last[i])
            {
                continue;
            }
            const auto a = values[first[i] - 1].timestamp;
            const auto b = values[last[i] - 1].timestamp;
            if (a == MTL::CounterErrorValue || b == MTL::CounterErrorValue || b < a || a < gpu || b > gpuEnd)
            {
                continue;
            }
            interval.durationMs = double((b - a) * nsPerTick / 1e6L);
            if (std::isfinite(interval.durationMs) && interval.durationMs >= 0 &&
                interval.durationMs <= double(detail::timingCpuNow() - sample.requested) / 1e6)
            {
                interval.status = SubmissionTimingStatus::Available;
            }
        }
    }
};

std::shared_ptr<PassCounters> createPassCounters(MTL::Device* device)
{
    auto counters = std::make_shared<PassCounters>();
    counters->device = device;
    if (!class_respondsToSelector(object_getClass(reinterpret_cast<id>(device)), sel_registerName("sampleTimestamps:gpuTimestamp:")) ||
        !class_respondsToSelector(object_getClass(reinterpret_cast<id>(device)), sel_registerName("counterSets")) ||
        !device->supportsCounterSampling(MTL::CounterSamplingPointAtStageBoundary))
    {
        return counters;
    }
    auto* sets = device->counterSets();
    for (NS::UInteger i = 0; sets && i < sets->count(); ++i)
    {
        auto* set = sets->object<MTL::CounterSet>(i);
        if (!set->name()->isEqualToString(MTL::CommonCounterSetTimestamp))
        {
            continue;
        }
        bool timestamp = false;
        auto* names = set->counters();
        for (NS::UInteger j = 0; names && j < names->count(); ++j)
        {
            timestamp |= names->object<MTL::Counter>(j)->name()->isEqualToString(MTL::CommonCounterTimestamp);
        }
        if (!timestamp)
        {
            continue;
        }
        auto* descriptor = MTL::CounterSampleBufferDescriptor::alloc()->init();
        descriptor->setCounterSet(set);
        descriptor->setSampleCount(PassCounters::maximumSamples);
        descriptor->setStorageMode(MTL::StorageModeShared);
        NS::Error* error = nullptr;
        counters->buffer = device->newCounterSampleBuffer(descriptor, &error);
        descriptor->release();
        if (counters->buffer)
        {
            device->sampleTimestamps(&counters->cpu, &counters->gpu);
        }
        break;
    }
    return counters;
}
}

MTL::CullMode metalCullMode(gpu::CullMode cullMode)
{
    switch (cullMode)
    {
    case gpu::CullMode::None:
        return MTL::CullModeNone;
    case gpu::CullMode::Front:
        return MTL::CullModeFront;
    case gpu::CullMode::Back:
        return MTL::CullModeBack;
    }
    return MTL::CullModeNone;
}

MTL::Winding metalFrontFaceWinding(gpu::FrontFace frontFace)
{
    switch (frontFace)
    {
    case gpu::FrontFace::Clockwise:
        return MTL::WindingClockwise;
    case gpu::FrontFace::CounterClockwise:
        return MTL::WindingCounterClockwise;
    }
    return MTL::WindingCounterClockwise;
}

namespace {
NS::String* encoderLabel(MTL::CommandBuffer* command, const char* role)
{
    auto* label = command->label();
    const auto prefix = label && label->utf8String() ? label->utf8String() : "native-command-buffer";
    const auto name = std::string(prefix) + '-' + role + '-' + std::to_string(base::Log::nextDiagnosticIdentity());
    return NS::String::string(name.c_str(), NS::UTF8StringEncoding);
}
}

CommandBuffer::CommandBuffer(metal::Device* device, MTL::CommandBuffer* cmd)
    : _device(device), _cmd(cmd)
{
    if (_cmd)
    {
        _cmd->retain();
    }
}

CommandBuffer::~CommandBuffer()
{
    if (_computeEncoder)
    {
        _computeEncoder->release();
        _computeEncoder = nullptr;
    }
    if (_encoder)
    {
        _encoder->release();
        _encoder = nullptr;
    }
    if (_passDesc)
    {
        _passDesc->release();
        _passDesc = nullptr;
    }
    if (_cmd)
    {
        _cmd->release();
        _cmd = nullptr;
    }
}

void CommandBuffer::begin()
{
    if (base::Log::deepDebugEnabled())
    {
        _diagnosticDraws = _diagnosticDispatches = _diagnosticCopies = 0;
    }
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.begin", _diagnosticIdentity.value);
    if (_recording || _submitted)
    {
        throw std::logic_error("Metal command buffer cannot begin again");
    }
    beginRecordingCompletion();
    _executable = false;
    _recording = true;
}

SubmissionTimingStatus CommandBuffer::requestSubmissionTiming(const SubmissionTimingRequest& request) noexcept
{
    if (!_recording || hasActiveScope() || _submissionTiming || !_timingState ||
        !_timingState->capabilities.supported || !_cmd ||
        !class_respondsToSelector(object_getClass(reinterpret_cast<id>(_cmd)), sel_registerName("GPUStartTime")) ||
        !class_respondsToSelector(object_getClass(reinterpret_cast<id>(_cmd)), sel_registerName("GPUEndTime")))
    {
        return SubmissionTimingStatus::Unsupported;
    }
    auto ticket = _timingState->reserve(request);
    if (!ticket)
    {
        return SubmissionTimingStatus::Dropped;
    }
    _submissionTiming = ticket;
    try
    {
        try
        {
            if (request.passTiming)
            {
                ticket->resource = createPassCounters(_device->handle());
            }
            auto counters = std::static_pointer_cast<PassCounters>(ticket->resource);
            ticket->sample.intervalCapability = counters && counters->buffer ?
                base::GpuProfileGranularity::EncoderEnvelope : base::GpuProfileGranularity::None;
            ticket->resolve = [counters](SubmissionTimingResult& result)
            {
                if (counters)
                {
                    counters->resolve(result);
                }
                return result.status;
            };
        }
        catch (...)
        {
            // Total command-buffer timing remains usable without counters.
        }
        // Weak capture avoids native command -> handler -> ticket ownership
        // cycles when a recording is abandoned without ever being committed.
        std::weak_ptr<detail::SubmissionTimingTicket> weak = ticket;
        _cmd->addCompletedHandler(MTL::HandlerFunction([weak](MTL::CommandBuffer* native)
        {
            if (auto timing = weak.lock())
            {
                const auto first = native->GPUStartTime();
                const auto last = native->GPUEndTime();
                const bool valid = native->status() == MTL::CommandBufferStatusCompleted &&
                    std::isfinite(first) && std::isfinite(last) && first > 0 && last >= first;
                timing->completeNative(valid ? SubmissionTimingStatus::Available :
                    native->status() == MTL::CommandBufferStatusError ? SubmissionTimingStatus::Failed :
                    SubmissionTimingStatus::Unavailable, valid ? (last - first) * 1000.0 : 0.0);
            }
        }));
    }
    catch (...)
    {
        ticket->complete(false);
    }
    return SubmissionTimingStatus::Pending;
}

void CommandBuffer::timingIntervalMarker(uint32_t index, bool) noexcept
{
    auto& interval = _submissionTiming->sample.intervals[index];
    auto counters = std::static_pointer_cast<PassCounters>(_submissionTiming->resource);
    if (!_recording || hasActiveScope() || !counters || !counters->buffer)
    {
        interval.status = SubmissionTimingStatus::Unsupported;
    }
    else
    {
        interval.granularity = base::GpuProfileGranularity::EncoderEnvelope;
    }
}

// Return a natural encoder's pair, and associate all enclosing whole-pass scopes.
uint32_t CommandBuffer::timingEncoderSamples() noexcept
{
    if (!_submissionTiming || !_submissionTiming->resource)
    {
        return 0;
    }
    auto counters = std::static_pointer_cast<PassCounters>(_submissionTiming->resource);
    if (!counters->buffer)
    {
        return 0;
    }
    bool active = false;
    auto& sample = _submissionTiming->sample;
    for (uint32_t i = 0; i < sample.intervalCount; ++i)
    {
        auto& interval = sample.intervals[i];
        if (!interval.ended && interval.status == SubmissionTimingStatus::Pending)
        {
            if (counters->used + 2 > PassCounters::maximumSamples)
            {
                interval.status = SubmissionTimingStatus::Dropped;
            }
            else
            {
                active = true;
                if (!counters->first[i])
                {
                    counters->first[i] = counters->used + 1;
                }
                counters->last[i] = counters->used + 2;
            }
        }
    }
    if (!active)
    {
        return 0;
    }
    counters->used += 2;
    return counters->used - 1; // one-based first index
}

void CommandBuffer::attachRenderTiming() noexcept
{
    const auto first = timingEncoderSamples();
    if (first)
    {
        auto counters = std::static_pointer_cast<PassCounters>(_submissionTiming->resource);
        auto* attachment = _passDesc->sampleBufferAttachments()->object(0);
        attachment->setSampleBuffer(counters->buffer);
        attachment->setStartOfVertexSampleIndex(first - 1);
        attachment->setEndOfVertexSampleIndex(MTL::CounterDontSample);
        attachment->setStartOfFragmentSampleIndex(MTL::CounterDontSample);
        attachment->setEndOfFragmentSampleIndex(first);
    }
}

MTL::ComputeCommandEncoder* CommandBuffer::createComputeEncoder()
{
    const auto first = timingEncoderSamples();
    if (!first)
    {
        return _cmd->computeCommandEncoder();
    }
    auto counters = std::static_pointer_cast<PassCounters>(_submissionTiming->resource);
    auto* descriptor = MTL::ComputePassDescriptor::alloc()->init();
    auto* attachment = descriptor->sampleBufferAttachments()->object(0);
    attachment->setSampleBuffer(counters->buffer);
    attachment->setStartOfEncoderSampleIndex(first - 1);
    attachment->setEndOfEncoderSampleIndex(first);
    auto* encoder = _cmd->computeCommandEncoder(descriptor);
    descriptor->release();
    return encoder;
}

void CommandBuffer::omitBlitTiming() noexcept
{
    // Blits have no stage-boundary samples in this path. Never present an
    // envelope omitting its leading/trailing transfers as a complete interval.
    if (_submissionTiming)
    {
        auto& sample = _submissionTiming->sample;
        for (uint32_t i = 0; i < sample.intervalCount; ++i)
        {
            if (!sample.intervals[i].ended)
            {
                sample.intervals[i].status = SubmissionTimingStatus::Unsupported;
            }
        }
    }
}

void CommandBuffer::end()
{
    bg2e_deep_trace("metal", "command.summary", "command=" << _diagnosticIdentity.value << " draws=" << _diagnosticDraws << " dispatches=" << _diagnosticDispatches << " copies=" << _diagnosticCopies);
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.end", _diagnosticIdentity.value);
    if (!_recording || _passDesc)
    {
        throw std::logic_error("Metal command buffer must close its render scope before end");
    }
    if (_computeEncoder)
    {
        _computeEncoder->endEncoding();
        _computeEncoder->release();
        _computeEncoder = nullptr;
    }
    _boundComputePipeline = nullptr;
    _recording = false;
    _executable = true;
}

bool CommandBuffer::hasActiveScope() const
{
    return _passDesc || _encoder || _computeEncoder;
}

void CommandBuffer::transition(gpu::Image* image, ImageLayout newLayout)
{
    if (!image)
    {
        throw std::invalid_argument("Image transition requires an image");
    }
    transition(image, newLayout, image->fullRange());
}

void CommandBuffer::transition(gpu::Image* image, ImageLayout newLayout, const ImageSubresourceRange& range)
{
    if (!_recording || hasActiveScope() || !dynamic_cast<metal::Image*>(image) || !image->isValid() || image->device() != _device)
    {
        throw std::logic_error("Image transition requires a valid recording device outside active scopes");
    }
    image->validateRange(range);
    image->validateLayout(newLayout);
    // Private textures are hazard-tracked; native encoder boundaries order
    // writes on this queue. This is per-subresource API state bookkeeping.
    image->setLayout(range, newLayout);
}

void CommandBuffer::beginRendering(const RenderingDescription& description)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    if (!_recording || hasActiveScope() || !_device)
    {
        throw std::logic_error("Attachment rendering requires recording outside another scope");
    }
    const auto extent = validateRendering(description, *_device);
    for (const auto& attachment : description.colors)
    {
        if (!dynamic_cast<metal::Image*>(attachment.image))
        {
            throw std::invalid_argument("Color attachment is not a Metal image");
        }
    }
    if (description.depth && !dynamic_cast<metal::Image*>(description.depth->image))
    {
        throw std::invalid_argument("Depth attachment is not a Metal image");
    }
    const auto loadOperation = [](AttachmentLoadOperation operation)
    {
        switch (operation)
        {
        case AttachmentLoadOperation::Load:
            return MTL::LoadActionLoad;
        case AttachmentLoadOperation::Clear:
            return MTL::LoadActionClear;
        case AttachmentLoadOperation::DontCare:
            return MTL::LoadActionDontCare;
        }
        return MTL::LoadActionDontCare;
    };
    const auto storeOperation = [](AttachmentStoreOperation operation)
    {
        return operation == AttachmentStoreOperation::Store ? MTL::StoreActionStore : MTL::StoreActionDontCare;
    };
    _passDesc = MTL::RenderPassDescriptor::alloc()->init();
    for (size_t i = 0; i < description.colors.size(); ++i)
    {
        const auto& attachment = description.colors[i];
        auto* image = static_cast<metal::Image*>(attachment.image);
        auto* native = _passDesc->colorAttachments()->object(i);
        native->setTexture(image->texture());
        native->setLevel(attachment.subresource.baseMipLevel);
        native->setSlice(attachment.subresource.baseArrayLayer);
        native->setLoadAction(loadOperation(attachment.load));
        native->setStoreAction(storeOperation(attachment.store));
        MTL::ClearColor clear;
        if (isUnsignedIntegerFormat(image->pixelFormat()))
        {
            const auto& value = attachment.clear.unsignedInteger;
            clear = MTL::ClearColor(value[0], value[1], value[2], value[3]);
        }
        else if (isSignedIntegerFormat(image->pixelFormat()))
        {
            const auto& value = attachment.clear.signedInteger;
            clear = MTL::ClearColor(value[0], value[1], value[2], value[3]);
        }
        else
        {
            const auto& value = attachment.clear.floatingPoint;
            clear = MTL::ClearColor(value.r, value.g, value.b, value.a);
        }
        native->setClearColor(clear);
    }
    if (description.depth)
    {
        const auto& attachment = *description.depth;
        auto* image = static_cast<metal::Image*>(attachment.image);
        auto* native = _passDesc->depthAttachment();
        native->setTexture(image->texture());
        native->setLevel(attachment.subresource.baseMipLevel);
        native->setSlice(attachment.subresource.baseArrayLayer);
        native->setLoadAction(loadOperation(attachment.load));
        native->setStoreAction(storeOperation(attachment.store));
        native->setClearDepth(attachment.clearDepth);
        if (hasStencil(image->pixelFormat()))
        {
            auto* stencil = _passDesc->stencilAttachment();
            stencil->setTexture(image->texture());
            stencil->setLevel(attachment.subresource.baseMipLevel);
            stencil->setSlice(attachment.subresource.baseArrayLayer);
            stencil->setLoadAction(loadOperation(attachment.load));
            stencil->setStoreAction(storeOperation(attachment.store));
            stencil->setClearStencil(attachment.clearStencil);
        }
    }
    _attachmentRendering = description;
    _attachmentExtent = extent;
    _renderFrame = nullptr;
    _renderColorImage = nullptr;
    _renderDepthImage = nullptr;
    _renderingCubeMap = false;
    _renderCubeMap = nullptr;
}

void CommandBuffer::beginRendering(gpu::SurfaceFrame* frame)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    if (!_recording || hasActiveScope())
    {
        throw std::logic_error("Rendering requires recording outside another active scope");
    }
    _attachmentRendering.reset();
    if (_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::beginRendering: a compute scope is still active; call endCompute() before beginRendering()");
    }

    _renderFrame = dynamic_cast<metal::SurfaceFrame*>(frame);
    if (!_renderFrame)
    {
        throw std::runtime_error("metal::CommandBuffer::beginRendering: not a metal::SurfaceFrame");
    }

    _renderColorImage = nullptr;
    _renderDepthImage = nullptr;
    _renderingCubeMap = false;
    _renderCubeMap = nullptr;

    _passDesc = MTL::RenderPassDescriptor::alloc()->init();

    auto* colorImg = dynamic_cast<metal::Image*>(_renderFrame->colorImage());
    if (colorImg && colorImg->texture())
    {
        _passDesc->colorAttachments()->object(0)->setTexture(colorImg->texture());
        _passDesc->colorAttachments()->object(0)->setLoadAction(MTL::LoadActionLoad);
        _passDesc->colorAttachments()->object(0)->setStoreAction(MTL::StoreActionStore);
    }

    auto* depthImg = dynamic_cast<metal::Image*>(_renderFrame->depthImage());
    if (depthImg && depthImg->isValid() && depthImg->texture())
    {
        _passDesc->depthAttachment()->setTexture(depthImg->texture());
        _passDesc->depthAttachment()->setLoadAction(MTL::LoadActionDontCare);
        _passDesc->depthAttachment()->setStoreAction(MTL::StoreActionStore);
    }
}

void CommandBuffer::beginRendering(gpu::Image* colorImage, uint32_t mipLevel)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    RenderingDescription description;
    description.colors.push_back({colorImage});
    description.colors.back().subresource = {mipLevel, 1, 0, 1};
    beginRendering(description);
}

void CommandBuffer::beginRendering(gpu::Image* colorImage, gpu::Image* depthImage, uint32_t mipLevel)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    RenderingDescription description;
    description.colors.push_back({colorImage});
    description.colors.back().subresource = {mipLevel, 1, 0, 1};
    if (depthImage)
    {
        description.depth = DepthAttachmentDescription{depthImage, AttachmentLoadOperation::Clear};
        description.depth->subresource = {mipLevel, 1, 0, 1};
    }
    beginRendering(description);
}

void CommandBuffer::beginRendering(gpu::CubeMap* cubemap, CubemapFace face, uint32_t mipLevel)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    if (!cubemap || !cubemap->isValid() || static_cast<uint32_t>(face) >= 6)
    {
        throw std::invalid_argument("Cubemap rendering requires a valid cube and face");
    }
    RenderingDescription description;
    description.colors.push_back({cubemap->image()});
    description.colors.back().subresource = {mipLevel, 1, static_cast<uint32_t>(face), 1};
    beginRendering(description);
}

void CommandBuffer::clearColor(uint32_t attachmentIndex, const gpu::Color& color)
{
    if (!_passDesc || _encoder)
    {
        throw std::logic_error("Clear color must precede render encoder materialization");
    }
    const size_t count = _attachmentRendering ? _attachmentRendering->colors.size() : 1;
    if (attachmentIndex >= count)
    {
        throw std::out_of_range("Color attachment index is out of range");
    }
    if (_attachmentRendering)
    {
        auto& attachment = _attachmentRendering->colors[attachmentIndex];
        if (isUnsignedIntegerFormat(attachment.image->pixelFormat()) || isSignedIntegerFormat(attachment.image->pixelFormat()))
        {
            throw std::invalid_argument("Use typed integer clear values in RenderingDescription");
        }
        attachment.load = AttachmentLoadOperation::Clear;
        attachment.clear.floatingPoint = color;
    }
    if (_passDesc)
    {
        auto* colorAtt = _passDesc->colorAttachments()->object(attachmentIndex);
        colorAtt->setLoadAction(MTL::LoadActionClear);
        colorAtt->setClearColor(MTL::ClearColor(color.r, color.g, color.b, color.a));
    }
}

void CommandBuffer::clearDepth(float depth)
{
    if (!_passDesc || _encoder || !std::isfinite(depth) || depth < 0.0f || depth > 1.0f)
    {
        throw std::logic_error("Clear depth must precede render encoder materialization with a valid value");
    }
    if (_attachmentRendering)
    {
        if (!_attachmentRendering->depth)
        {
            throw std::invalid_argument("No depth attachment");
        }
        _attachmentRendering->depth->load = AttachmentLoadOperation::Clear;
        _attachmentRendering->depth->clearDepth = depth;
    }
    if (_passDesc)
    {
        _passDesc->depthAttachment()->setLoadAction(MTL::LoadActionClear);
        _passDesc->depthAttachment()->setClearDepth(depth);
    }
}

void CommandBuffer::endRendering()
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.endRendering", _diagnosticIdentity.value);
    // If the encoder was never created (clear-only frame, e.g. example 04),
    // create it now so the clear LoadAction still resolves, then end it.
    if (!_encoder && _passDesc && _cmd)
    {
        attachRenderTiming();
        _encoder = _cmd->renderCommandEncoder(_passDesc);
        if (_encoder)
        {
            _encoder->setLabel(encoderLabel(_cmd, "clear-encoder"));
            _encoder->retain(); // Balance the scope's owned release.
        }
    }
    if (_encoder)
    {
        _encoder->endEncoding();
        _encoder->release();
        _encoder = nullptr;
    }
    if (_passDesc)
    {
        _passDesc->release();
        _passDesc = nullptr;
    }
    _boundPipeline = nullptr;
    _boundLayout = nullptr;
    _attachmentRendering.reset();
    _renderFrame = nullptr;
    _renderColorImage = nullptr;
    _renderDepthImage = nullptr;
    _renderingCubeMap = false;
    _renderCubeMap = nullptr;
    _boundIndexBuffer = nullptr;
    _boundIndexBufferOffset = 0;
}

MTL::RenderPassDescriptor* CommandBuffer::renderPassDescriptor() const
{
    if (!_recording || !_passDesc || _computeEncoder)
    {
        throw std::logic_error("Metal renderPassDescriptor requires an active render scope.");
    }
    return _passDesc;
}

MTL::RenderCommandEncoder* CommandBuffer::materializeRenderEncoder()
{
    renderPassDescriptor(); // Validate the scope before emitting native commands.
    ensureRenderEncoder();
    return _encoder;
}

void CommandBuffer::ensureRenderEncoder()
{
    if (_encoder)
    {
        return;
    }
    if (_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::ensureRenderEncoder: a compute scope is still active; call endCompute() before rendering");
    }
    if (!_passDesc || !_cmd)
    {
        throw std::runtime_error("metal::CommandBuffer::ensureRenderEncoder: no active render pass");
    }
    attachRenderTiming();
    _encoder = _cmd->renderCommandEncoder(_passDesc);
    if (_encoder)
    {
        _encoder->setLabel(encoderLabel(_cmd, "render-encoder"));
        _encoder->retain(); // Native result is autoreleased.
    }
    if (!_encoder)
    {
        throw std::runtime_error("metal::CommandBuffer::ensureRenderEncoder: failed to create render encoder");
    }
}

void CommandBuffer::bindPipeline(gpu::GraphicsPipeline* pipeline)
{
    auto* metalPipeline = dynamic_cast<metal::GraphicsPipeline*>(pipeline);
    if (!metalPipeline)
    {
        throw std::runtime_error("metal::CommandBuffer::bindPipeline: not a metal::GraphicsPipeline");
    }

    if (_attachmentRendering)
    {
        if (!metalPipeline->isValid() || metalPipeline->device() != _device)
        {
            throw std::invalid_argument("Pipeline must belong to the rendering device");
        }
        validatePipelineAttachments(*_attachmentRendering, *metalPipeline);
    }
    ensureRenderEncoder();
    _encoder->setRenderPipelineState(metalPipeline->renderPipelineState());
    _encoder->setCullMode(metalCullMode(metalPipeline->cullMode()));
    _encoder->setFrontFacingWinding(metalFrontFaceWinding(metalPipeline->frontFace()));
    _encoder->setDepthStencilState(metalPipeline->depthStencilState());

    if (_attachmentRendering)
    {
        MTL::Viewport viewport{0.0, 0.0, static_cast<double>(_attachmentExtent.width),
            static_cast<double>(_attachmentExtent.height), 0.0, 1.0};
        _encoder->setViewport(viewport);
        const auto r = _attachmentRendering->scissor.value_or(
            ScissorRegion{0, 0, _attachmentExtent.width, _attachmentExtent.height});
        _encoder->setScissorRect(MTL::ScissorRect{r.x, r.y, r.width, r.height});
    }

    if (_renderingCubeMap && _renderCubeMap)
    {
        uint32_t mipSize = std::max(1u, _renderCubeMap->size() >> _renderCubeMipLevel);
        MTL::Viewport viewport;
        viewport.originX = 0.0;
        viewport.originY = 0.0;
        viewport.width = static_cast<double>(mipSize);
        viewport.height = static_cast<double>(mipSize);
        viewport.znear = 0.0;
        viewport.zfar = 1.0;
        _encoder->setViewport(viewport);

        MTL::ScissorRect scissor;
        scissor.x = 0;
        scissor.y = 0;
        scissor.width = mipSize;
        scissor.height = mipSize;
        _encoder->setScissorRect(scissor);
    }

    _boundPipeline = metalPipeline;
    _boundLayout = metalPipeline->layout();
}

void CommandBuffer::draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance)
{
    if (base::Log::deepDebugEnabled())
    {
        ++_diagnosticDraws;
    }
    ensureRenderEncoder();

    MTL::PrimitiveType primType = MTL::PrimitiveTypeTriangle;
    if (_boundPipeline)
    {
        switch (_boundPipeline->topology())
        {
        case gpu::PrimitiveTopology::TriangleList:
            primType = MTL::PrimitiveTypeTriangle;
            break;
        case gpu::PrimitiveTopology::TriangleStrip:
            primType = MTL::PrimitiveTypeTriangleStrip;
            break;
        case gpu::PrimitiveTopology::LineList:
            primType = MTL::PrimitiveTypeLine;
            break;
        case gpu::PrimitiveTopology::PointList:
            primType = MTL::PrimitiveTypePoint;
            break;
        }
    }

    _encoder->drawPrimitives(primType, firstVertex, vertexCount, instanceCount, firstInstance);
}

void CommandBuffer::beginCompute()
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginCompute", _diagnosticIdentity.value);
    if (_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::beginCompute: a compute scope is already active");
    }
    if (_encoder)
    {
        throw std::runtime_error("metal::CommandBuffer::beginCompute: cannot begin a compute scope while a rendering scope is active");
    }
    if (!_cmd)
    {
        throw std::runtime_error("metal::CommandBuffer::beginCompute: no command buffer");
    }
    _computeEncoder = createComputeEncoder();
    if (!_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::beginCompute: failed to create compute encoder");
    }
    _computeEncoder->setLabel(encoderLabel(_cmd, "compute-encoder"));
}

void CommandBuffer::endCompute()
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.endCompute", _diagnosticIdentity.value);
    if (!_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::endCompute: no active compute scope; call beginCompute() first");
    }
    _computeEncoder->endEncoding();
    _computeEncoder->release();
    _computeEncoder = nullptr;
    _boundComputePipeline = nullptr;
}

void CommandBuffer::bindPipeline(gpu::ComputePipeline* pipeline)
{
    if (!_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::bindPipeline(ComputePipeline): no active compute scope; call beginCompute() first");
    }

    auto* metalPipeline = dynamic_cast<metal::ComputePipeline*>(pipeline);
    if (!metalPipeline)
    {
        throw std::runtime_error("metal::CommandBuffer::bindPipeline(ComputePipeline): not a metal::ComputePipeline");
    }

    _computeEncoder->setComputePipelineState(metalPipeline->computePipelineState());
    _boundComputePipeline = metalPipeline;
    _boundLayout = metalPipeline->layout();
}

void CommandBuffer::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
{
    if (base::Log::deepDebugEnabled())
    {
        ++_diagnosticDispatches;
    }
    if (!_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::dispatch: no active compute scope; call beginCompute() first");
    }

    // Use 16x16 threads-per-group to match the GLSL local_size_x/y convention.
    // The groupCountX/Y/Z parameters are treated as threadgroup counts (matching
    // Vulkan's dispatch model). Compute kernels that need a different threadgroup
    // size can be added later; for now 16x16 covers the gradient and typical
    // image-processing dispatches.
    constexpr NS::UInteger kThreadGroupWidth = 16;
    constexpr NS::UInteger kThreadGroupHeight = 16;

    MTL::Size threadsPerGroup = MTL::Size::Make(kThreadGroupWidth, kThreadGroupHeight, 1);
    MTL::Size threadGroups = MTL::Size::Make(groupCountX, groupCountY, groupCountZ);
    _computeEncoder->dispatchThreadgroups(threadGroups, threadsPerGroup);
}

void CommandBuffer::pushConstants(ShaderStage stage, uint32_t offset, uint32_t size, const void* data)
{
    (void)offset;

    if (!_boundLayout)
    {
        throw std::runtime_error("metal::CommandBuffer::pushConstants: no pipeline bound");
    }

    auto binding = _boundLayout->pushConstantBufferIndex(stage);
    switch (stage)
    {
    case ShaderStage::Vertex:
        ensureRenderEncoder();
        _encoder->setVertexBytes(data, size, binding);
        break;
    case ShaderStage::Fragment:
        ensureRenderEncoder();
        _encoder->setFragmentBytes(data, size, binding);
        break;
    case ShaderStage::Compute:
    case ShaderStage::RayGeneration:
    case ShaderStage::Miss:
    case ShaderStage::ClosestHit:
    case ShaderStage::AnyHit:
        if (!_computeEncoder)
        {
            throw std::runtime_error("metal::CommandBuffer::pushConstants: no active compute scope; call beginCompute() first");
        }
        _computeEncoder->setBytes(data, size, binding);
        break;
    default:
        break;
    }
}

void CommandBuffer::bindResourceSet(gpu::GraphicsPipeline* /*pipeline*/, uint32_t /*setIndex*/, gpu::ResourceSet* set)
{
    base::CpuProfileScope profile("metal.bindResources.graphicsAndResidency");
    auto* metalSet = dynamic_cast<metal::ResourceSet*>(set);
    if (!metalSet || metalSet->device() != _device || !metalSet->isValid())
    {
        throw std::runtime_error("metal::CommandBuffer::bindResourceSet(GraphicsPipeline): not a metal::ResourceSet");
    }

    ensureRenderEncoder();

    for (const auto& entry : metalSet->entries())
    {
        if (entry.texture)
        {
            switch (entry.stage)
            {
            case ShaderStage::Vertex:
                _encoder->setVertexTexture(entry.texture, entry.index);
                break;
            case ShaderStage::Fragment:
                _encoder->setFragmentTexture(entry.texture, entry.index);
                break;
            default:
                break;
            }
        }
        if (entry.sampler)
        {
            switch (entry.stage)
            {
            case ShaderStage::Vertex:
                _encoder->setVertexSamplerState(entry.sampler, entry.index);
                break;
            case ShaderStage::Fragment:
                _encoder->setFragmentSamplerState(entry.sampler, entry.index);
                break;
            default:
                break;
            }
        }
        if (entry.buffer)
        {
            switch (entry.stage)
            {
            case ShaderStage::Vertex:
                _encoder->setVertexBuffer(entry.buffer, 0, entry.index);
                break;
            case ShaderStage::Fragment:
                _encoder->setFragmentBuffer(entry.buffer, 0, entry.index);
                break;
            default:
                break;
            }
        }
        if (entry.rtScene)
        {
            // The primitive acceleration structures referenced by the instance
            // acceleration structure must be made resident before use.
            for (auto* prim : entry.rtScene->referencedPrimitives())
            {
                _encoder->useResource(prim, MTL::ResourceUsageRead);
            }
            switch (entry.stage)
            {
            case ShaderStage::Vertex:
                _encoder->setVertexAccelerationStructure(entry.rtScene->handle(), entry.index);
                break;
            case ShaderStage::Fragment:
                _encoder->setFragmentAccelerationStructure(entry.rtScene->handle(), entry.index);
                break;
            default:
                break;
            }
        }
    }
}

void CommandBuffer::bindResourceSet(gpu::ComputePipeline* /*pipeline*/, uint32_t /*setIndex*/, gpu::ResourceSet* set)
{
    base::CpuProfileScope profile("metal.bindResources.computeAndResidency");
    if (!_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::bindResourceSet(ComputePipeline): no active compute scope; call beginCompute() first");
    }

    auto* metalSet = dynamic_cast<metal::ResourceSet*>(set);
    if (!metalSet || metalSet->device() != _device || !metalSet->isValid())
    {
        throw std::runtime_error("metal::CommandBuffer::bindResourceSet(ComputePipeline): not a metal::ResourceSet");
    }

    for (const auto& entry : metalSet->entries())
    {
        for (auto* texture : entry.indirectTextures)
        {
            _computeEncoder->useResource(texture, MTL::ResourceUsageRead);
        }
        if (entry.texture)
        {
            _computeEncoder->setTexture(entry.texture, entry.index);
        }
        if (entry.sampler)
        {
            _computeEncoder->setSamplerState(entry.sampler, entry.index);
        }
        if (entry.buffer)
        {
            _computeEncoder->setBuffer(entry.buffer, 0, entry.index);
        }
        if (entry.rtScene)
        {
            for (auto* prim : entry.rtScene->referencedPrimitives())
            {
                _computeEncoder->useResource(prim, MTL::ResourceUsageRead);
            }
            _computeEncoder->setAccelerationStructure(entry.rtScene->handle(), entry.index);
        }
    }
}

void CommandBuffer::bindVertexBuffer(uint32_t binding, gpu::Buffer* buffer, uint64_t offset)
{
    auto* metalBuf = dynamic_cast<metal::Buffer*>(buffer);
    if (!metalBuf)
    {
        throw std::runtime_error("metal::CommandBuffer::bindVertexBuffer: not a metal::Buffer");
    }

    ensureRenderEncoder();
    _encoder->setVertexBuffer(metalBuf->handle(), static_cast<NS::UInteger>(offset), binding);
}

void CommandBuffer::bindIndexBuffer(gpu::Buffer* buffer, uint64_t offset)
{
    auto* metalBuf = dynamic_cast<metal::Buffer*>(buffer);
    if (!metalBuf)
    {
        throw std::runtime_error("metal::CommandBuffer::bindIndexBuffer: not a metal::Buffer");
    }

    _boundIndexBuffer = metalBuf->handle();
    _boundIndexBufferOffset = static_cast<NS::UInteger>(offset);
}

void CommandBuffer::drawIndexed(uint32_t indexCount, uint32_t instanceCount,
                                uint32_t firstIndex, int32_t vertexOffset,
                                uint32_t firstInstance)
{
    if (base::Log::deepDebugEnabled())
    {
        ++_diagnosticDraws;
    }
    ensureRenderEncoder();

    if (!_boundIndexBuffer)
    {
        throw std::runtime_error("metal::CommandBuffer::drawIndexed: no index buffer bound");
    }

    MTL::PrimitiveType primType = MTL::PrimitiveTypeTriangle;
    if (_boundPipeline)
    {
        switch (_boundPipeline->topology())
        {
        case gpu::PrimitiveTopology::TriangleList:
            primType = MTL::PrimitiveTypeTriangle;
            break;
        case gpu::PrimitiveTopology::TriangleStrip:
            primType = MTL::PrimitiveTypeTriangleStrip;
            break;
        case gpu::PrimitiveTopology::LineList:
            primType = MTL::PrimitiveTypeLine;
            break;
        case gpu::PrimitiveTopology::PointList:
            primType = MTL::PrimitiveTypePoint;
            break;
        }
    }

    NS::UInteger byteOffset = _boundIndexBufferOffset + static_cast<NS::UInteger>(firstIndex) * sizeof(uint32_t);

    _encoder->drawIndexedPrimitives(
        primType,
        static_cast<NS::UInteger>(indexCount),
        MTL::IndexTypeUInt32,
        _boundIndexBuffer,
        byteOffset,
        static_cast<NS::UInteger>(instanceCount),
        static_cast<NS::Integer>(vertexOffset),
        static_cast<NS::UInteger>(firstInstance));
}

bool GuiAtlasCopy::record(gpu::CommandBuffer& command, gpu::Image& atlas, gpu::Image& target, uint32_t x, uint32_t y)
{
    auto* buffer = dynamic_cast<CommandBuffer*>(&command);
    auto* source = dynamic_cast<Image*>(&atlas);
    auto* destination = dynamic_cast<Image*>(&target);
    if (!buffer || !buffer->_recording || !buffer->handle() || !source || !destination ||
        command.hasActiveScope() || buffer->_device != atlas.device() || !validGuiTile(atlas, target, x, y))
    {
        return false;
    }
    if (base::Log::deepDebugEnabled())
    {
        ++buffer->_diagnosticCopies;
    }
    buffer->omitBlitTiming();
    auto* encoder = buffer->handle()->blitCommandEncoder();
    if (!encoder)
    {
        return false;
    }
    encoder->setLabel(encoderLabel(buffer->handle(), "gui-atlas-copy"));
    encoder->copyFromTexture(source->texture(), 0, 0, MTL::Origin{x, y, 0},
        MTL::Size{target.width(), target.height(), 1}, destination->texture(), 0, 0, MTL::Origin{0, 0, 0});
    encoder->endEncoding();
    return true;
}

void CommandBuffer::copyImage(gpu::Image* source, gpu::Image* destination)
{
    copyImage(ImageView{source, {}}, ImageView{destination, {}});
}

void CommandBuffer::copyImage(const ImageView& source, const ImageView& destination)
{
    if (base::Log::deepDebugEnabled())
    {
        ++_diagnosticCopies;
    }
    if (!_recording || hasActiveScope() || !_device || !_cmd)
    {
        throw std::logic_error("Image copies require recording outside active scopes");
    }
    validateCopy(source, destination, *_device);
    auto* nativeSource = dynamic_cast<metal::Image*>(source.image);
    auto* nativeDestination = dynamic_cast<metal::Image*>(destination.image);
    if (!nativeSource || !nativeDestination)
    {
        throw std::invalid_argument("Image copy requires Metal images");
    }
    const auto extent = source.image->mipExtent(source.range.baseMipLevel);
    omitBlitTiming();
    auto* encoder = _cmd->blitCommandEncoder();
    if (encoder)
    {
        encoder->setLabel(encoderLabel(_cmd, "blit-encoder"));
    }
    if (!encoder)
    {
        throw std::runtime_error("Metal copy blit encoder creation failed");
    }
    encoder->copyFromTexture(nativeSource->texture(), source.range.baseArrayLayer, source.range.baseMipLevel,
        MTL::Origin{0, 0, 0}, MTL::Size{extent.width, extent.height, 1}, nativeDestination->texture(),
        destination.range.baseArrayLayer, destination.range.baseMipLevel, MTL::Origin{0, 0, 0});
    encoder->endEncoding();
}

void CommandBuffer::generateMipmaps(gpu::Image* image, ImageLayout finalLayout)
{
    auto* native = dynamic_cast<metal::Image*>(image);
    if (!_recording || hasActiveScope() || !native || !_device || !_cmd)
    {
        throw std::logic_error("Mipmap generation requires recording outside active scopes");
    }
    validateMipmapGeneration(*image, *_device, finalLayout);
    if (image->mipLevels() > 1)
    {
        transition(image, ImageLayout::TransferSrc, {0, 1, 0, image->arrayLayers()});
        transition(image, ImageLayout::TransferDst, {1, image->mipLevels() - 1, 0, image->arrayLayers()});
        omitBlitTiming();
        auto* encoder = _cmd->blitCommandEncoder();
        if (encoder)
        {
            encoder->setLabel(encoderLabel(_cmd, "blit-encoder"));
        }
        if (!encoder)
        {
            throw std::runtime_error("Metal mipmap blit encoder creation failed");
        }
        encoder->generateMipmaps(native->texture());
        encoder->endEncoding();
    }
    transition(image, finalLayout);
}

void CommandBuffer::blitImage(gpu::Image* source, gpu::Image* destination)
{
    if (!source || !destination || source->size() != destination->size())
    {
        throw std::invalid_argument("Metal blitImage does not rescale textures; use a rendering/compute resampler");
    }
    copyImage(source, destination);
}

void CommandBuffer::buildRayTracingMesh(gpu::RayTracingMesh* mesh)
{
    auto* metalMesh = dynamic_cast<metal::RayTracingMesh*>(mesh);
    if (!metalMesh)
    {
        throw std::runtime_error("metal::CommandBuffer::buildRayTracingMesh: not a metal::RayTracingMesh");
    }
    if (_encoder || _computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::buildRayTracingMesh: an encoding scope is still active");
    }
    metalMesh->build(_cmd);
}

void CommandBuffer::buildRayTracingScene(gpu::RayTracingScene* scene)
{
    auto* metalScene = dynamic_cast<metal::RayTracingScene*>(scene);
    if (!metalScene)
    {
        throw std::runtime_error("metal::CommandBuffer::buildRayTracingScene: not a metal::RayTracingScene");
    }
    if (_encoder || _computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::buildRayTracingScene: an encoding scope is still active");
    }
    metalScene->build(_cmd);
}

void CommandBuffer::bindPipeline(gpu::RayTracingPipeline* pipeline)
{
    auto* metalPipeline = dynamic_cast<metal::RayTracingPipeline*>(pipeline);
    if (!metalPipeline)
    {
        throw std::runtime_error("metal::CommandBuffer::bindPipeline(RayTracingPipeline): not a metal::RayTracingPipeline");
    }

    // Create compute encoder if not already active
    if (!_computeEncoder)
    {
        if (!_cmd)
        {
            throw std::runtime_error("metal::CommandBuffer::bindPipeline(RayTracingPipeline): no command buffer");
        }
        _computeEncoder = createComputeEncoder();
        if (!_computeEncoder)
        {
            throw std::runtime_error("metal::CommandBuffer::bindPipeline(RayTracingPipeline): failed to create compute encoder");
        }
    }

    _computeEncoder->setComputePipelineState(metalPipeline->computePipelineState());
    _boundComputePipeline = nullptr;
    _boundRayTracingPipeline = metalPipeline;
    _boundLayout = metalPipeline->layout();
}

void CommandBuffer::bindResourceSet(gpu::RayTracingPipeline* /*pipeline*/, uint32_t /*setIndex*/, gpu::ResourceSet* set)
{
    base::CpuProfileScope profile("metal.bindResources.tracingAndResidency");
    if (!_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::bindResourceSet(RayTracingPipeline): no active compute scope");
    }

    auto* metalSet = dynamic_cast<metal::ResourceSet*>(set);
    if (!metalSet || metalSet->device() != _device || !metalSet->isValid())
    {
        throw std::runtime_error("metal::CommandBuffer::bindResourceSet(RayTracingPipeline): not a metal::ResourceSet");
    }

    // Reuse the same resource binding logic as compute pipelines
    for (const auto& entry : metalSet->entries())
    {
        for (auto* texture : entry.indirectTextures)
        {
            _computeEncoder->useResource(texture, MTL::ResourceUsageRead);
        }
        if (entry.texture)
        {
            _computeEncoder->setTexture(entry.texture, entry.index);
        }
        if (entry.sampler)
        {
            _computeEncoder->setSamplerState(entry.sampler, entry.index);
        }
        if (entry.buffer)
        {
            _computeEncoder->setBuffer(entry.buffer, 0, entry.index);
        }
        if (entry.rtScene)
        {
            for (auto* prim : entry.rtScene->referencedPrimitives())
            {
                _computeEncoder->useResource(prim, MTL::ResourceUsageRead);
            }
            _computeEncoder->setAccelerationStructure(entry.rtScene->handle(), entry.index);
        }
    }
}

void CommandBuffer::traceRays(uint32_t width, uint32_t height, uint32_t depth)
{
    if (!_computeEncoder)
    {
        throw std::runtime_error("metal::CommandBuffer::traceRays: no active compute scope; call bindPipeline(RayTracingPipeline) first");
    }

    // Use 8x8 threadgroups to match the Metal shader threadgroup_size
    constexpr NS::UInteger kThreadGroupWidth = 8;
    constexpr NS::UInteger kThreadGroupHeight = 8;

    MTL::Size threadsPerGroup = MTL::Size::Make(kThreadGroupWidth, kThreadGroupHeight, 1);
    MTL::Size threadGroups = MTL::Size::Make(
        (width + kThreadGroupWidth - 1) / kThreadGroupWidth,
        (height + kThreadGroupHeight - 1) / kThreadGroupHeight,
        depth);
    _computeEncoder->dispatchThreadgroups(threadGroups, threadsPerGroup);
}

bool CommandBuffer::isValid() const
{
    return _cmd != nullptr;
}

#else

CommandBuffer::~CommandBuffer()
{
}

void CommandBuffer::begin()
{
    if (base::Log::deepDebugEnabled())
    {
        _diagnosticDraws = _diagnosticDispatches = _diagnosticCopies = 0;
    }
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.begin", _diagnosticIdentity.value);
}

void CommandBuffer::timingIntervalMarker(uint32_t index, bool) noexcept
{
    _submissionTiming->sample.intervals[index].status = SubmissionTimingStatus::Unsupported;
}

SubmissionTimingStatus CommandBuffer::requestSubmissionTiming(const SubmissionTimingRequest&) noexcept
{
    return SubmissionTimingStatus::Unsupported;
}

void CommandBuffer::end()
{
    bg2e_deep_trace("metal", "command.summary", "command=" << _diagnosticIdentity.value << " draws=" << _diagnosticDraws << " dispatches=" << _diagnosticDispatches << " copies=" << _diagnosticCopies);
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.end", _diagnosticIdentity.value);
}

bool CommandBuffer::hasActiveScope() const
{
    return false;
}

void CommandBuffer::transition(gpu::Image*, ImageLayout, const ImageSubresourceRange&)
{
    throw std::runtime_error("Metal backend is not available on this platform");
}

void CommandBuffer::copyImage(const ImageView&, const ImageView&)
{
    if (base::Log::deepDebugEnabled())
    {
        ++_diagnosticCopies;
    }
    throw std::runtime_error("Metal backend is not available on this platform");
}

void CommandBuffer::generateMipmaps(gpu::Image*, ImageLayout)
{
    throw std::runtime_error("Metal backend is not available on this platform");
}

void CommandBuffer::transition(gpu::Image*, ImageLayout)
{
}

void CommandBuffer::beginRendering(const RenderingDescription&)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    throw std::runtime_error("Metal backend is not available on this platform");
}

void CommandBuffer::beginRendering(gpu::SurfaceFrame*)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    if (_attachmentRendering)
    {
        throw std::logic_error("Close attachment rendering before opening another scope");
    }
    _attachmentRendering.reset();
}

void CommandBuffer::beginRendering(gpu::Image*, uint32_t)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    if (_attachmentRendering)
    {
        throw std::logic_error("Close attachment rendering before opening another scope");
    }
    _attachmentRendering.reset();
}

void CommandBuffer::beginRendering(gpu::Image*, gpu::Image*, uint32_t)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    if (_attachmentRendering)
    {
        throw std::logic_error("Close attachment rendering before opening another scope");
    }
    _attachmentRendering.reset();
}

void CommandBuffer::beginRendering(gpu::CubeMap*, CubemapFace, uint32_t)
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginRendering", _diagnosticIdentity.value);
    if (_attachmentRendering)
    {
        throw std::logic_error("Close attachment rendering before opening another scope");
    }
    _attachmentRendering.reset();
}

void CommandBuffer::endRendering()
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.endRendering", _diagnosticIdentity.value);
}

void CommandBuffer::beginCompute()
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.beginCompute", _diagnosticIdentity.value);
}

void CommandBuffer::endCompute()
{
    detail::DiagnosticScope diagnosticScope("metal", "CommandBuffer.endCompute", _diagnosticIdentity.value);
}

void CommandBuffer::clearColor(uint32_t, const gpu::Color&)
{
}

void CommandBuffer::clearDepth(float)
{
}

void CommandBuffer::bindPipeline(gpu::GraphicsPipeline*)
{
}

void CommandBuffer::draw(uint32_t, uint32_t, uint32_t, uint32_t)
{
    if (base::Log::deepDebugEnabled())
    {
        ++_diagnosticDraws;
    }
}

void CommandBuffer::bindPipeline(gpu::ComputePipeline*)
{
}

void CommandBuffer::dispatch(uint32_t, uint32_t, uint32_t)
{
    if (base::Log::deepDebugEnabled())
    {
        ++_diagnosticDispatches;
    }
}

void CommandBuffer::pushConstants(ShaderStage, uint32_t, uint32_t, const void*)
{
}

void CommandBuffer::bindResourceSet(gpu::GraphicsPipeline*, uint32_t, gpu::ResourceSet*)
{
}

void CommandBuffer::bindResourceSet(gpu::ComputePipeline*, uint32_t, gpu::ResourceSet*)
{
}

void CommandBuffer::bindVertexBuffer(uint32_t, gpu::Buffer*, uint64_t)
{
}

void CommandBuffer::bindIndexBuffer(gpu::Buffer*, uint64_t)
{
}

void CommandBuffer::drawIndexed(uint32_t, uint32_t, uint32_t, int32_t, uint32_t)
{
    if (base::Log::deepDebugEnabled())
    {
        ++_diagnosticDraws;
    }
}

void CommandBuffer::copyImage(gpu::Image*, gpu::Image*)
{
}

void CommandBuffer::blitImage(gpu::Image*, gpu::Image*)
{
}

void CommandBuffer::buildRayTracingMesh(gpu::RayTracingMesh*)
{
}

void CommandBuffer::buildRayTracingScene(gpu::RayTracingScene*)
{
}

void CommandBuffer::bindPipeline(gpu::RayTracingPipeline*)
{
}

void CommandBuffer::bindResourceSet(gpu::RayTracingPipeline*, uint32_t, gpu::ResourceSet*)
{
}

void CommandBuffer::traceRays(uint32_t, uint32_t, uint32_t)
{
}

bool CommandBuffer::isValid() const
{
    return false;
}

#endif

}
}
}
