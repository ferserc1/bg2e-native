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

#include <bg2e/utils/OffscreenCapture.hpp>

#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/RenderSettingsPreferences.hpp>
#include <bg2e/draw/SettingsCodec.hpp>
#include <bg2e/draw/pipeline/FrameAccumulator.hpp>
#include <bg2e/draw/pipeline/RenderTarget.hpp>
#include <bg2e/gpu/Device.hpp>

#include <limits>

namespace bg2e::utils {

OffscreenCapture::OffscreenCapture(draw::Engine& engine) : _engine(engine)
{
}

OffscreenCapture::~OffscreenCapture()
{
    if (_renderer)
    {
        _renderer->cleanup();
    }
}

std::vector<uint8_t> OffscreenCapture::capture(const OffscreenCaptureRequest& request)
{
    if (!request.scene || request.size.isZero() || request.frames == 0)
    {
        throw std::invalid_argument("Offscreen capture requires a scene, size and sample count");
    }

    auto* device = _engine.device();
    if (!device || !device->isValid())
    {
        throw std::logic_error("Offscreen capture requires an initialized draw device");
    }
    const auto settingsSnapshot = request.graphicsSettings
        ? draw::SettingsCodec::stringify(*request.graphicsSettings) : std::string{};
    constexpr auto format = gpu::PixelFormat::R8G8B8A8_UNORM;
    if (!_output || _output->size() != request.size)
    {
        _output = draw::pipeline::RenderTarget::create(
            _engine, request.size, format, "offscreen-capture-output");
    }

    try
    {
        if (_renderer && (_renderer->configuration().environment != request.environment ||
                          _settingsSnapshot != settingsSnapshot))
        {
            auto previousRenderer = std::move(_renderer);
            previousRenderer->cleanup();
        }
        if (!_renderer)
        {
            _nextFrameNumber = 0;
            _renderer = std::make_unique<draw::RendererDeferred>(std::filesystem::path{}, 1);
            draw::RendererConfiguration configuration;
            configuration.outputExtent = configuration.internalExtent = request.size;
            configuration.outputFormat = format;
            configuration.environment = request.environment;
            _renderer->initialize(_engine, std::move(configuration));
            if (request.graphicsSettings)
            {
                draw::RenderSettingsPreferences settings;
                settings.bind(*_renderer);
                const auto result = settings.restore(request.graphicsSettings.get());
                if (!result.valid())
                {
                    std::string message = "Invalid offscreen capture graphics settings";
                    for (const auto& issue : result.issues)
                    {
                        message += "\n" + issue.path + ": " + issue.message;
                    }
                    throw std::invalid_argument(message);
                }
            }
            _settingsSnapshot = settingsSnapshot;
        }

        // Window scaling can reconstruct a large output from very few pixels.
        // Captures render geometry at the requested size, with native AA if selected.
        if (_renderer->upscaleMode() != draw::UpscaleMode::Native)
        {
            _renderer->setUpscaleMode(draw::UpscaleMode::Native);
        }
        const auto& configuration = _renderer->configuration();
        if (configuration.outputExtent != request.size || configuration.internalExtent != request.size ||
            _renderer->needsReconfiguration())
        {
            _renderer->resize(request.size, request.size);
        }
        _renderer->setCamera(request.view, request.projection);
        const draw::UpscalerCamera defaults;
        const auto lens = request.lens.value_or(
            OffscreenCaptureLens{defaults.nearPlane, defaults.farPlane, defaults.verticalFov});
        _renderer->setCameraParameters(lens.nearPlane, lens.farPlane, lens.verticalFovRadians);
        _renderer->setFlatBackground(request.flatBackground);
        _renderer->attachScene(request.scene);
        if (!_renderer->environmentError().empty())
        {
            throw std::runtime_error(_renderer->environmentError());
        }
        if (request.frames > std::numeric_limits<uint64_t>::max() - _nextFrameNumber)
        {
            throw std::overflow_error("Offscreen capture frame sequence exhausted");
        }

        draw::pipeline::FrameAccumulator accumulator;
        accumulator.reset(request.size, request.frames);
        std::shared_ptr<gpu::Image> sample;
        std::vector<uint8_t> sceneSnapshot;
        uint64_t lastFrameNumber = 0;
        // Attaching a scene resets its histories, but the live renderer's frame
        // sequence must keep advancing across capture jobs.
        while (!accumulator.complete())
        {
            lastFrameNumber = _nextFrameNumber++;
            device->immediateSubmit([&](gpu::CommandBuffer* command)
            {
                draw::FrameContext frame{_engine, *command, *_output, request.size,
                    lastFrameNumber, 0, 0.0f, lastFrameNumber, 0.0f};
                _renderer->update(frame);
                auto signature = _renderer->sceneFingerprint();
                if (!sceneSnapshot.empty() && signature != sceneSnapshot)
                {
                    throw std::logic_error("Scene changed during offscreen capture accumulation");
                }
                sceneSnapshot = std::move(signature);
                sample = _renderer->recordLinear(frame);
            });
            accumulator.add(*sample);
        }
        accumulator.resolveInto(*sample);
        device->immediateSubmit([&](gpu::CommandBuffer* command)
        {
            draw::FrameContext frame{_engine, *command, *_output, request.size,
                lastFrameNumber, 0, 0.0f, lastFrameNumber, 0.0f};
            _renderer->recordFinal(frame, *sample);
            command->transition(_output.get(), gpu::ImageLayout::TransferSrc);
        });
        std::vector<uint8_t> pixels;
        _output->readPixels(pixels, _output->fullRange(), gpu::ImageLayout::TransferSrc);
        _renderer->attachScene(nullptr);
        return pixels;
    }
    catch (...)
    {
        if (_renderer)
        {
            auto failedRenderer = std::move(_renderer);
            failedRenderer->cleanup();
        }
        _output.reset();
        throw;
    }
}

}
