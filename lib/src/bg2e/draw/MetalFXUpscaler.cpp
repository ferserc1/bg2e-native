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

#include <bg2e/draw/MetalFXUpscaler.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/Renderer.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <bg2e/base/Log.hpp>
#include <bg2e/draw/pipeline/RenderTarget.hpp>
#include <bg2e/draw/pipeline/SMAAProcessor.hpp>
#include <bg2e/reflection/Builder.hpp>
#include "../gpu/metal/MetalFXSpatialDispatch.hpp"
#include <stdexcept>
#include <vector>

namespace bg2e::draw {

namespace {
float halton(uint32_t index, uint32_t base)
{
    float result = 0, weight = 1;
    while (index)
    {
        weight /= float(base);
        result += weight * float(index % base);
        index /= base;
    }
    return result;
}

bool finite(const glm::mat4& matrix)
{
    for (unsigned column = 0; column < 4; ++column)
    {
        for (unsigned row = 0; row < 4; ++row)
        {
            if (!std::isfinite(matrix[column][row]))
            {
                return false;
            }
        }
    }
    return true;
}
}

struct MetalFXUpscaler::InputAA {
    pipeline::SMAAProcessor processor;
    std::vector<std::shared_ptr<const gpu::detail::RecordingCompletion>> recordings;
    gpu::Size2D output;
    bool native;

    explicit InputAA(const UpscalerConfiguration& configuration)
        : processor(pipeline::SMAAConfiguration{configuration.shaderRoot}),
          recordings(configuration.frameSlots),
          output(configuration.outputExtent),
          native(configuration.internalExtent == output)
    {
        processor.setEnabled(true);
    }
};

std::string MetalFXUpscaler::identifier() const
{
    // Preserve the existing settings and reflection key.
    return "bg2e.draw.metalfx.temporal.v1";
}

std::string MetalFXUpscaler::label() const
{
    return _temporal ? "Apple MetalFX Temporal Upscaling" : "Apple MetalFX Spatial Upscaling";
}

UpscalerRequirements MetalFXUpscaler::requirements() const
{
    // The bridge owns its storage output and copies into the renderer's target.
    return _temporal ? UpscalerRequirements{true,true,true,false} : UpscalerRequirements{};
}

UpscaleMethod MetalFXUpscaler::selectedMethod() const
{
    return _temporal ? UpscaleMethod::MetalFXTemporal : UpscaleMethod::MetalFXSpatial;
}

bool MetalFXUpscaler::supportsMethod(UpscaleMethod method) const
{
    return (method == UpscaleMethod::MetalFXSpatial && _spatialSupported) ||
        (method == UpscaleMethod::MetalFXTemporal && _temporalSupported);
}

void MetalFXUpscaler::selectMethod(UpscaleMethod method)
{
    // Defer all GPU work to the renderer's synchronized resize boundary.
    _temporal = method == UpscaleMethod::MetalFXTemporal;
    setEnabled(_temporal || method == UpscaleMethod::MetalFXSpatial);
}

void MetalFXUpscaler::initialize(Engine& engine, const UpscalerConfiguration& configuration)
{
    if (_engine)
    {
        throw std::logic_error("Clean up MetalFX before initialization");
    }
    _engine = &engine;
    _spatialSupported = engine.backendType() == gpu::BackendType::Metal &&
        gpu::metal::MetalFXSpatialDispatch::supportsDevice(*engine.device());
    _temporalSupported = engine.backendType() == gpu::BackendType::Metal &&
        gpu::metal::MetalFXBridge::supportsDevice(*engine.device());
    resize(configuration);
}

void MetalFXUpscaler::resize(const UpscalerConfiguration& configuration)
{
    if (!_engine)
    {
        throw std::logic_error("Initialize MetalFX before resizing");
    }
    // Renderer/delegate owns synchronization; never rebuild in prepare/record.
    releaseResources();
    _configuration = configuration;
    _builtTemporal = _temporal;
    _reported = false;
    _failed = false;
    _cameraSupported = true;
    _opaqueMotionStatus = _temporal ? "Disabled or unavailable" : "MetalFX Spatial uses color only";
    reset();
    _builtEnabled = _enabled;
    _error.clear();
    if (!_enabled)
    {
        return;
    }
    if (!backendSupported())
    {
        _error = label() + " requires a supported Metal device. Using bilinear reconstruction.";
        return;
    }
    try
    {
        if (_temporal)
        {
            initializeTemporal();
        }
        else
        {
            initializeSpatial();
        }
    }
    catch (const std::exception& error)
    {
        _error = label() + " initialization failed: " + error.what() + "; bilinear reconstruction active";
        releaseResources();
        bg2e_log_warning << _error << bg2e_log_end;
    }
}

void MetalFXUpscaler::initializeSpatial()
{
    const auto& configuration = _configuration;
    if (configuration.internalExtent.isZero() || !configuration.frameSlots)
    {
        throw std::invalid_argument("MetalFX requires a valid extent and frame slots");
    }
    if (configuration.internalExtent != configuration.outputExtent &&
        !gpu::metal::MetalFXSpatialDispatch::initialize(_bridge,*_engine->device(),configuration.internalExtent,configuration.outputExtent,configuration.frameSlots))
    {
        bg2e_log_warning << _bridge.status() << bg2e_log_end;
        return;
    }
    _inputAA = std::make_shared<InputAA>(configuration);
    _inputAA->processor.initialize(*_engine->device(),_engine->backendType(),configuration.frameSlots);
    if (!_inputAA->processor.available())
    {
        bg2e_log_warning << status() << bg2e_log_end;
    }
}

void MetalFXUpscaler::initializeTemporal()
{
    const auto& configuration = _configuration;
    if (!_bridge.initialize(*_engine->device(),configuration.internalExtent,configuration.outputExtent,configuration.frameSlots))
    {
        bg2e_log_warning << _bridge.status() << bg2e_log_end;
        return;
    }
    gpu::PipelineLayoutDescription layout;
    layout.debugName = "metal-fxupscaler-layout-pipeline-layout";
    layout.resourceBindings.push_back({0,{0,0},gpu::ResourceType::SampledImage,gpu::ShaderStage::Fragment,1});
    layout.resourceBindings.push_back({0,{1,0},gpu::ResourceType::Sampler,gpu::ShaderStage::Fragment,1});
    layout.pushConstants.push_back({0,128,gpu::ShaderStage::Fragment});
    _motion.initialize(*_engine,configuration.shaderRoot,"draw/upscale/motion",
        _engine->device()->createPipelineLayout(layout),gpu::PixelFormat::R16G16_SFLOAT,configuration.frameSlots);
    layout.pushConstants.clear();
    _depth.initialize(*_engine,configuration.shaderRoot,"draw/upscale/metalfx_depth",
        _engine->device()->createPipelineLayout(layout),gpu::PixelFormat::R32_SFLOAT,configuration.frameSlots);
    for (uint32_t index = 0; index < configuration.frameSlots; ++index)
    {
        Slot slot;
        gpu::ImageDescription image;
        image.size = configuration.internalExtent;
        image.format = gpu::PixelFormat::R16G16_SFLOAT;
        image.usage = gpu::ImageUsage::Sampled | gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::TransferSrc;
        image.debugName = "draw MetalFX complete opaque motion slot " + std::to_string(index);
        slot.motion = _engine->device()->createImage(image);
        image.format = gpu::PixelFormat::R32_SFLOAT;
        image.debugName = "draw MetalFX normalized opaque depth slot " + std::to_string(index);
        slot.depth = _engine->device()->createImage(image);
        _slots.push_back(std::move(slot));
    }
    try
    {
        gpu::PipelineLayoutDescription opaqueLayout;
        opaqueLayout.debugName = "metal-fxupscaler-opaque-layout-pipeline-layout";
        for (uint32_t index = 0; index < 3; ++index)
        {
            opaqueLayout.resourceBindings.push_back({0,{index,index},gpu::ResourceType::SampledImage,gpu::ShaderStage::Fragment,1});
            opaqueLayout.resourceBindings.push_back({0,{index+3,index},gpu::ResourceType::Sampler,gpu::ShaderStage::Fragment,1});
        }
        opaqueLayout.pushConstants.push_back({0,128,gpu::ShaderStage::Fragment});
        _opaqueMotion.initialize(*_engine,configuration.shaderRoot,"draw/upscale/motion_opaque",
            _engine->device()->createPipelineLayout(opaqueLayout),gpu::PixelFormat::R16G16_SFLOAT,configuration.frameSlots);
        _opaqueMotionReady = true;
        _opaqueMotionStatus = "Opaque object vectors with per-pixel camera/depth fallback";
    }
    catch (const std::exception& error)
    {
        _opaqueMotion.cleanup();
        _opaqueMotionStatus = std::string("Camera-only fallback: ") + error.what();
    }
}

bool MetalFXUpscaler::enabled() const
{
    return _enabled;
}

void MetalFXUpscaler::setEnabled(bool value)
{
    _enabled = value;
}

bool MetalFXUpscaler::needsRebuild() const
{
    return _enabled != _builtEnabled || (_enabled && _temporal != _builtTemporal);
}

bool MetalFXUpscaler::available() const
{
    if (!_enabled || needsRebuild() || _failed)
    {
        return false;
    }
    if (_temporal)
    {
        return _bridge.available() && !_slots.empty();
    }
    return _inputAA && (_inputAA->native ? _inputAA->processor.available() : _bridge.available());
}

bool MetalFXUpscaler::sdkAvailable() const
{
    return _temporal ? gpu::metal::MetalFXBridge::sdkAvailable() : gpu::metal::MetalFXSpatialDispatch::sdkAvailable();
}

bool MetalFXUpscaler::backendSupported() const
{
    return supportsMethod(selectedMethod());
}

bool MetalFXUpscaler::opaqueMotionAvailable() const
{
    return available() && _opaqueMotionReady;
}

const std::string& MetalFXUpscaler::opaqueMotionStatus() const
{
    return _opaqueMotionStatus;
}

std::string MetalFXUpscaler::status() const
{
    if (!_enabled)
    {
        return "Disabled; bilinear reconstruction active";
    }
    if (!_error.empty())
    {
        return _error;
    }
    if (needsRebuild())
    {
        return label() + " pending synchronized rebuild";
    }
    if (_temporal && !_cameraSupported)
    {
        return "MetalFX Temporal requires a finite conventional perspective camera. Using unjittered bilinear reconstruction.";
    }
    if (!_inputAA)
    {
        return _bridge.status();
    }
    if (_inputAA->native)
    {
        return _inputAA->processor.available() ? "Native resolution with SMAA 1x" :
            _inputAA->processor.status() + ". Using full-resolution color without SMAA.";
    }
    if (!_bridge.available())
    {
        return _bridge.status();
    }
    return _inputAA->processor.available() ? "SMAA 1x before MetalFX Spatial (linear HDR)" :
        _inputAA->processor.status() + ". MetalFX Spatial is using unfiltered color.";
}

glm::mat4 MetalFXUpscaler::prepare(const UpscalerCamera& camera, uint64_t frame)
{
    if (!_temporal || needsRebuild())
    {
        return camera.projection;
    }
    const bool supported = finite(camera.view) && finite(camera.projection) &&
        std::abs(glm::determinant(camera.view)) > 1e-8f && std::abs(glm::determinant(camera.projection)) > 1e-8f &&
        std::abs(camera.projection[2][3] + 1.0f) < 0.0001f && std::abs(camera.projection[3][3]) < 0.0001f &&
        std::isfinite(camera.nearPlane) && std::isfinite(camera.farPlane) &&
        camera.nearPlane > 0 && camera.farPlane > camera.nearPlane &&
        camera.projection[2][2] < 0 && camera.projection[3][2] < 0;
    if (supported != _cameraSupported || camera.projection != _previousProjection ||
        (!_reset && (frame <= _lastSceneFrame || frame - _lastSceneFrame != 1)))
    {
        reset();
    }
    _cameraSupported = supported;
    _previousProjection = camera.projection;
    if (!available() || !supported)
    {
        return camera.projection;
    }
    const double scale = std::max(double(_configuration.outputExtent.width) / _configuration.internalExtent.width,
        double(_configuration.outputExtent.height) / _configuration.internalExtent.height);
    const auto phases = uint32_t(std::max(8.0,std::ceil(8.0 * scale * scale)));
    const auto index = uint32_t(frame % phases) + 1;
    const float x = halton(index,2) - 0.5f;
    const float y = halton(index,3) - 0.5f;
    glm::mat4 offset{1};
    offset[3][0] = 2 * x / float(_configuration.internalExtent.width);
    offset[3][1] = -2 * y / float(_configuration.internalExtent.height);
    return offset * camera.projection;
}

bool MetalFXUpscaler::record(const UpscalerInput& input)
{
    if (!_engine)
    {
        return false;
    }
    if (&input.frame.engine != _engine)
    {
        throw std::invalid_argument("MetalFX input must belong to its initialized engine");
    }
    input.opaqueMotion.validate(*_engine->device(),_configuration.internalExtent);
    if (!available())
    {
        return false;
    }
    return _temporal ? recordTemporal(input) : recordSpatial(input);
}

bool MetalFXUpscaler::recordSpatial(const UpscalerInput& input)
{
    auto& command = input.frame.commandBuffer;
    const auto recording = command.recordingCompletion();
    const auto slot = input.frame.frameSlot;
    if (!recording || command.hasActiveScope() || slot >= _inputAA->recordings.size())
    {
        throw std::invalid_argument("MetalFX requires an acquired slot and active recording outside encoder scopes");
    }
    auto& previous = _inputAA->recordings[slot];
    if (previous && !previous->retired())
    {
        throw std::logic_error("MetalFX SMAA slot is still in flight");
    }
    const auto validColor = [this](gpu::Image& image, gpu::Size2D extent)
    {
        return image.isValid() && image.device() == _engine->device() && image.size() == extent &&
            image.pixelFormat() == gpu::PixelFormat::R16G16B16A16_SFLOAT &&
            image.imageType() == gpu::ImageType::Image2D && image.arrayLayers() == 1 && image.mipLevels() == 1;
    };
    if (!validColor(input.color,_configuration.internalExtent) || !validColor(input.output,_inputAA->output))
    {
        throw std::invalid_argument("MetalFX requires matching single-level RGBA16F color targets");
    }
    previous = recording;
    // SMAA owns its intermediate textures and bindings until this slot is retired.
    const auto filtered = _inputAA->processor.process({command,slot,input.frame.frameNumber,input.color});
    if (_inputAA->native)
    {
        pipeline::RenderTarget::copy(command,*filtered.image,input.output);
    }
    else
    {
        const gpu::metal::MetalFXSpatialDispatch dispatch{command,*filtered.image,input.output,slot};
        if (!dispatch.record(_bridge))
        {
            bg2e_log_warning << _bridge.status() << bg2e_log_end;
            return false;
        }
    }
    reportRecording(input, _inputAA->native ? "native-copy" : "spatial", bool(filtered.owner));
    return true;
}

void MetalFXUpscaler::reportRecording(const UpscalerInput& input, const char* mode, bool smaa)
{
    if (_reported)
    {
        return;
    }
    bg2e_log_info << "MetalFX recorded input=" << input.color.width() << 'x' << input.color.height()
        << " output=" << input.output.width() << 'x' << input.output.height()
        << " SMAA=" << (smaa ? "on" : "off") << " mode=" << mode << bg2e_log_end;
    _reported = true;
}

bool MetalFXUpscaler::recordTemporal(const UpscalerInput& input)
{
    if (!_cameraSupported)
    {
        return false;
    }
    const auto recording = input.frame.commandBuffer.recordingCompletion();
    if (!recording || input.frame.commandBuffer.hasActiveScope())
    {
        throw std::invalid_argument("MetalFX requires an active command recording outside encoder scopes");
    }
    if (!_reset && (!_previousRecording ||
        (!_previousRecording->wasSubmitted() && _previousRecording != recording) ||
        input.camera.projection != _recordedProjection || input.frame.sceneFrameNumber <= _lastSceneFrame ||
        input.frame.sceneFrameNumber - _lastSceneFrame != 1))
    {
        _reset = true;
    }
    const auto recordedJitter = input.jitteredProjection * glm::inverse(input.camera.projection);
    const float jitterX = recordedJitter[3][0] * float(_configuration.internalExtent.width) * 0.5f;
    const float jitterY = -recordedJitter[3][1] * float(_configuration.internalExtent.height) * 0.5f;
    if (!std::isfinite(jitterX) || !std::isfinite(jitterY))
    {
        throw std::invalid_argument("MetalFX recorded projection must encode finite pixel jitter");
    }
    auto& slot = _slots.at(input.frame.frameSlot);
    if (slot.recording && slot.recording != recording && !slot.recording->retired())
    {
        throw std::logic_error("MetalFX motion/depth slot is still in flight");
    }
    if (!slot.prepared || slot.serial != input.frame.frameNumber)
    {
        slot.inputs.clear();
        slot.prepared = true;
        slot.serial = input.frame.frameNumber;
    }
    slot.recording = recording;
    struct Push {
        glm::mat4 currentFromJittered, previousFromJittered;
    };
    static_assert(sizeof(Push) == 128 && offsetof(Push,previousFromJittered) == 64);
    const auto viewProjection = input.camera.projection * input.camera.view;
    const auto inverseCurrent = glm::inverse(input.jitteredProjection * input.camera.view);
    const Push push{viewProjection * inverseCurrent,
        (_reset ? viewProjection : _previousViewProjection) * inverseCurrent};
    if (input.opaqueMotion.motion && opaqueMotionAvailable() && !_reset)
    {
        slot.inputs.push_back(input.opaqueMotion);
        _opaqueMotion.draw(input.frame,*slot.motion,{&input.opaqueDepth,input.opaqueMotion.token,input.opaqueMotion.motion},
            0,{},&push,sizeof(push));
    }
    else
    {
        _motion.draw(input.frame,*slot.motion,{&input.opaqueDepth},0,{},&push,sizeof(push));
    }
    // Convert D16/D32 opaque depth to the R32F contract required by the native scaler.
    _depth.draw(input.frame,*slot.depth,{&input.opaqueDepth},0,{});
    const bool result = _bridge.record({input.frame.commandBuffer,input.color,*slot.depth,*slot.motion,input.output,
        input.frame.frameSlot,jitterX,jitterY,_reset});
    if (!result)
    {
        _failed = true;
        _reset = true;
        _error = _bridge.status();
        bg2e_log_warning << _error << bg2e_log_end;
        return false;
    }
    reportRecording(input, "temporal", false);
    _previousRecording = recording;
    _recordedProjection = input.camera.projection;
    _previousViewProjection = viewProjection;
    _lastSceneFrame = input.frame.sceneFrameNumber;
    _reset = false;
    return true;
}

void MetalFXUpscaler::reset()
{
    _reset = true;
    _previousRecording.reset();
}

void MetalFXUpscaler::releaseResources()
{
    // Caller has drained this renderer's graphics stream.
    _opaqueMotion.cleanup();
    _motion.cleanup();
    _depth.cleanup();
    _slots.clear();
    _opaqueMotionReady = false;
    _bridge.cleanup();
    if (_inputAA)
    {
        _inputAA->processor.cleanup();
        _inputAA.reset();
    }
}

void MetalFXUpscaler::cleanup()
{
    releaseResources();
    _engine = nullptr;
    _spatialSupported = false;
    _temporalSupported = false;
    _opaqueMotionStatus = "Not initialized";
    reset();
    _error.clear();
}

reflection::TypeInfo MetalFXUpscaler::settingsType() const
{
    reflection::TypeInfoBuilder<MetalFXUpscaler> type(identifier());
    type.property("available",&MetalFXUpscaler::available).category("Capabilities");
    type.property("sdkAvailable",&MetalFXUpscaler::sdkAvailable).category("Capabilities");
    type.property("backendSupported",&MetalFXUpscaler::backendSupported).category("Capabilities");
    type.property("opaqueMotionAvailable",&MetalFXUpscaler::opaqueMotionAvailable).category("Capabilities");
    type.property("opaqueMotionStatus",&MetalFXUpscaler::opaqueMotionStatus).category("Capabilities");
    type.property("status",&MetalFXUpscaler::status).category("Capabilities");
    return type.build();
}
}
