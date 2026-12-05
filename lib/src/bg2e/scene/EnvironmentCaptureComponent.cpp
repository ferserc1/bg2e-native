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

#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/db/image.hpp>
#include <bg2e/draw/CubemapSceneRenderer.hpp>
#include <bg2e/draw/EquirectangularTextureGenerator.hpp>
#include <bg2e/gpu/Queue.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/utils/utils.hpp>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <future>
#include <thread>
#include <utility>

namespace bg2e::scene {

void EnvironmentCaptureComponent::loadResources(draw::Engine& engine, SceneLoadProgress*)
{
    _engine = &engine;
}

namespace {

struct CapturePixels {
    std::vector<uint8_t> rgba8;
    std::vector<float> rgba32;
};

struct OutputFile {
    std::filesystem::path target, staged, backup;
    bool backedUp = false;
    bool published = false;
};

// Only the file worker touches this transaction. One output is encoded at a time.
class CaptureFiles {
  public:
    CaptureFiles(const std::filesystem::path& directory, const std::string& baseName, bool faces, bool hdr)
        : staging(directory / (".capture-" + utils::uniqueId()))
    {
        const char* suffixes[] = {"_px", "_nx", "_py", "_ny", "_pz", "_nz"};
        for (unsigned i = 0; i < (faces ? 6u : 1u); ++i)
        {
            const auto name = baseName + (faces ? suffixes[i] : "") + (hdr ? ".hdr" : ".png");
            files.push_back({directory / name, staging / name, staging / ("backup-" + std::to_string(i))});
        }
    }

    ~CaptureFiles()
    {
        if (ownsStaging)
        {
            std::error_code ignored;
            std::filesystem::remove_all(staging, ignored);
        }
    }

    void write(unsigned index, gpu::Size2D size, CapturePixels pixels)
    {
        if (!ownsStaging)
        {
            if (!std::filesystem::create_directory(staging))
            {
                throw std::runtime_error("Unable to create capture staging directory");
            }
            ownsStaging = true;
        }
        if (!pixels.rgba32.empty())
        {
            db::saveImage(files[index].staged, pixels.rgba32.data(), size.width, size.height, 4);
        }
        else
        {
            db::saveImage(files[index].staged, pixels.rgba8.data(), size.width, size.height, 4);
        }
        if (index + 1 == files.size())
        {
            publish();
            std::error_code cleanupError;
            std::filesystem::remove_all(staging, cleanupError);
            ownsStaging = bool(cleanupError);
        }
    }

  private:
    void publish()
    {
        try
        {
            for (auto& file : files)
            {
                const auto status = std::filesystem::symlink_status(file.target);
                if (std::filesystem::exists(status))
                {
                    if (!std::filesystem::is_regular_file(status))
                    {
                        throw std::runtime_error("Invalid capture target: " + file.target.string());
                    }
                    std::filesystem::rename(file.target, file.backup);
                    file.backedUp = true;
                }
                std::filesystem::rename(file.staged, file.target);
                file.published = true;
            }
        }
        catch (...)
        {
            // If rollback itself fails, retain the backups for recovery.
            ownsStaging = false;
            for (auto it = files.rbegin(); it != files.rend(); ++it)
            {
                if (it->published)
                {
                    std::filesystem::remove(it->target);
                }
                if (it->backedUp)
                {
                    std::filesystem::rename(it->backup, it->target);
                }
            }
            ownsStaging = true;
            throw;
        }
    }

    std::filesystem::path staging;
    std::vector<OutputFile> files;
    bool ownsStaging = false;
};

class CaptureJob final : public EnvironmentExport {
  public:
    CaptureJob(draw::Engine& engine, draw::RendererConfiguration config, std::shared_ptr<Node> root,
        glm::vec3 origin, const EnvironmentCaptureComponent& settings)
        : engine(engine), faces(settings.asset() == EnvironmentCaptureComponent::Asset::Faces),
          hdr(settings.format() == EnvironmentCaptureComponent::Format::HDR),
          format(hdr ? gpu::PixelFormat::R32G32B32A32_SFLOAT : gpu::PixelFormat::R8G8B8A8_UNORM),
          files(std::make_shared<CaptureFiles>(settings.directory(), settings.baseName(), faces, hdr))
    {
        try
        {
            cube = capture.prepare(engine, std::move(config), std::move(root), origin,
                settings.faceSize(), settings.nearPlane(), settings.farPlane());
        }
        catch (...)
        {
            capture.finish();
            throw;
        }
        const auto n = cube->size();
        size = faces ? gpu::Size2D{n, n} : gpu::Size2D{4 * n, 2 * n};
    }

    ~CaptureJob() override
    {
        // Early shutdown may abandon a job between submit and the next poll.
        if (command || !captureFinished)
        {
            try
            {
                engine.device()->waitIdle();
                if (!captureFinished)
                {
                    capture.finish();
                }
            }
            catch (...)
            {
            }
        }
    }

    const std::string& message() const override
    {
        return status;
    }

    float progress() const override
    {
        const float converted = output + float(row) / size.height;
        return (face + converted) / (6 + outputCount());
    }

    Step advance() override
    {
        if (command)
        {
            if (!command->recordingCompletion()->completed())
            {
                return Step::WaitingForGpu;
            }
            command.reset();
            if (face < 6)
            {
                ++face;
                if (face < 6)
                {
                    status = "Rendering face " + std::to_string(face + 1) + " of 6";
                }
                else
                {
                    capture.finish();
                    captureFinished = true;
                    describeConversion();
                }
                return Step::Present;
            }
            readBand();
            if (row == size.height)
            {
                status = "Writing " + outputLabel();
                writer = std::async(std::launch::async, &CaptureFiles::write, files, output, size,
                    std::exchange(pixels, CapturePixels{}));
            }
            return Step::Present;
        }
        if (writer.valid())
        {
            if (writer.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            {
                return Step::Present;
            }
            writer.get();
            if (++output == outputCount())
            {
                return Step::Complete;
            }
            row = 0;
            recordBand = {};
            describeConversion();
            return Step::Present;
        }
        if (face < 6)
        {
            submit("environment-capture-face-" + std::to_string(face), [this](auto& cmd)
            {
                capture.recordFace(cmd, face);
            });
        }
        else
        {
            submitBand();
        }
        return Step::WaitingForGpu;
    }

  private:
    unsigned outputCount() const
    {
        return faces ? 6 : 1;
    }

    std::string outputLabel() const
    {
        return faces ? "face " + std::to_string(output + 1) + " of 6" : "panorama";
    }

    void describeConversion()
    {
        status = "Converting and reading " + outputLabel();
    }

    template<class Record>
    void submit(const std::string& name, Record record)
    {
        const auto& queue = engine.device()->graphicsQueue();
        auto next = queue.createCommandBuffer(name);
        next->begin();
        record(*next);
        next->end();
        queue.submit(next.get());
        command = std::move(next);
    }

    void submitBand()
    {
        if (!recordBand)
        {
            std::optional<gpu::CubemapFace> selected;
            if (faces)
            {
                selected = static_cast<gpu::CubemapFace>(output);
            }
            recordBand = draw::EquirectangularTextureGenerator::prepare(engine, *cube, format, 0, selected);
            const size_t channels = size_t(size.width) * size.height * 4;
            if (hdr)
            {
                pixels.rgba32.reserve(channels);
            }
            else
            {
                pixels.rgba8.reserve(channels);
            }
        }
        // readPixels is synchronous. Bound each transfer and reuse the band target.
        constexpr unsigned budget = 4 * 1024 * 1024;
        const uint32_t rows = std::min(size.height - row,
            std::max(1u, uint32_t(budget / (size.width * gpu::pixelFormatBytes(format)))));
        if (!band || band->size().height != rows)
        {
            band = engine.device()->createImage({.size = {size.width, rows}, .format = format,
                .usage = gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::TransferSrc | gpu::ImageUsage::Sampled,
                .debugName = "environment-capture-conversion-band"});
        }
        submit("environment-capture-convert-" + std::to_string(output) + "-row-" + std::to_string(row),
            [this](auto& cmd)
            {
                recordBand(cmd, *band, row);
            });
    }

    void readBand()
    {
        const gpu::ImageSubresourceRange range{0, 1, 0, 1};
        std::vector<uint8_t> bytes;
        band->readPixels(bytes, range, band->currentLayout(range));
        if (bytes.size() != size_t(size.width) * band->size().height * gpu::pixelFormatBytes(format))
        {
            throw std::runtime_error("Unexpected capture band byte count");
        }
        if (hdr)
        {
            const size_t offset = pixels.rgba32.size();
            pixels.rgba32.resize(offset + bytes.size() / sizeof(float));
            std::memcpy(pixels.rgba32.data() + offset, bytes.data(), bytes.size());
        }
        else
        {
            pixels.rgba8.insert(pixels.rgba8.end(), bytes.begin(), bytes.end());
        }
        row += band->size().height;
    }

    draw::Engine& engine;
    bool faces, hdr;
    gpu::PixelFormat format;
    std::shared_ptr<CaptureFiles> files;
    draw::CubemapSceneRenderer<> capture;
    bool captureFinished = false;
    std::shared_ptr<gpu::CubeMap> cube;
    std::shared_ptr<gpu::Image> band;
    draw::EquirectangularTextureGenerator::RecordBand recordBand;
    std::shared_ptr<gpu::CommandBuffer> command;
    gpu::Size2D size{};
    unsigned face = 0, output = 0, row = 0;
    CapturePixels pixels;
    std::future<void> writer;
    std::string status = "Rendering face 1 of 6";
};

}

std::unique_ptr<EnvironmentExport> EnvironmentCaptureComponent::beginExport()
{
    const std::filesystem::path stem(_baseName);
    if (!_engine || !ownerNode() || !scene() || !scene()->rootNode())
    {
        throw std::logic_error("Capture requires a scene and a loaded draw engine");
    }
    if (!std::filesystem::is_directory(_directory) || stem.empty() || stem != stem.filename() ||
        stem == "." || stem == ".." || _faceSize == 0 || _faceSize > 8192)
    {
        throw std::invalid_argument("Invalid export directory, base name or face resolution");
    }
    draw::RendererConfiguration config;
    config.globalIllumination = std::make_shared<draw::pipeline::RTGlobalIllumination>();
    config.globalIllumination->setEnabled(_globalIllumination.enabled);
    config.globalIllumination->setQuality(_globalIllumination.quality);
    config.globalIllumination->setSampleCount(_globalIllumination.sampleCount);
    config.globalIllumination->setUseBlueNoise(_globalIllumination.useBlueNoise);
    config.globalIllumination->setUseShadows(_globalIllumination.useShadows);
    config.globalIllumination->setShadowSamples(_globalIllumination.shadowSamples);
    config.globalIllumination->setBias(_globalIllumination.bias);
    config.globalIllumination->setMaxDistance(_globalIllumination.maxDistance);
    config.globalIllumination->setBounceCount(_globalIllumination.bounceCount);
    config.reflections = std::make_shared<draw::pipeline::RTReflections>();
    config.reflections->setEnabled(_reflections.enabled);
    config.reflections->setQuality(_reflections.quality);
    config.reflections->setSampleCount(_reflections.sampleCount);
    config.reflections->setUseBlueNoise(_reflections.useBlueNoise);
    config.reflections->setUseShadows(_reflections.useShadows);
    config.reflections->setShadowSamples(_reflections.shadowSamples);
    config.reflections->setBias(_reflections.bias);
    config.reflections->setMaxDistance(_reflections.maxDistance);
    config.reflections->setMaxRoughness(_reflections.maxRoughness);
    config.reflections->setRoughnessSpread(_reflections.roughnessSpread);
    config.indirectLighting = _globalIllumination.enabled
        ? draw::IndirectLightingMode::GlobalIllumination : draw::IndirectLightingMode::IBL;
    return std::make_unique<CaptureJob>(*_engine, std::move(config), scene()->rootNode()->shared_from_this(),
        glm::vec3(ownerNode()->worldMatrix()[3]), *this);
}

void EnvironmentCaptureComponent::exportAssets()
{
    auto job = beginExport();
    while (job->advance() != EnvironmentExport::Step::Complete)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

std::shared_ptr<Component> EnvironmentCaptureComponent::clone() const
{
    auto copy = std::make_shared<EnvironmentCaptureComponent>(*this);
    copy->_owner = nullptr;
    copy->_engine = nullptr;
    return copy;
}

std::shared_ptr<json::JsonNode> EnvironmentCaptureComponent::serialize(const std::filesystem::path& base)
{
    using namespace json;
    auto data = Component::serialize(base);
    auto& object = data->objectValue();
    object["asset"] = JSON((_asset == Asset::Faces ? "faces" : "panorama"));
    object["format"] = JSON((_format == Format::HDR ? "hdr" : "sdr"));
    object["directory"] = JSON(_directory.generic_string());
    object["baseName"] = JSON(_baseName);
    object["faceSize"] = JSON(_faceSize);
    object["nearPlane"] = JSON(_nearPlane);
    object["farPlane"] = JSON(_farPlane);
    object["globalIllumination"] = JSON(JsonObject{
        {"enabled", JSON(_globalIllumination.enabled)},
        {"quality", JSON(uint32_t(_globalIllumination.quality))},
        {"sampleCount", JSON(_globalIllumination.sampleCount)},
        {"useBlueNoise", JSON(_globalIllumination.useBlueNoise)},
        {"useShadows", JSON(_globalIllumination.useShadows)},
        {"shadowSamples", JSON(_globalIllumination.shadowSamples)},
        {"bias", JSON(_globalIllumination.bias)},
        {"maxDistance", JSON(_globalIllumination.maxDistance)},
        {"bounceCount", JSON(_globalIllumination.bounceCount)}});
    object["reflections"] = JSON(JsonObject{
        {"enabled", JSON(_reflections.enabled)},
        {"quality", JSON(uint32_t(_reflections.quality))},
        {"sampleCount", JSON(_reflections.sampleCount)},
        {"useBlueNoise", JSON(_reflections.useBlueNoise)},
        {"useShadows", JSON(_reflections.useShadows)},
        {"shadowSamples", JSON(_reflections.shadowSamples)},
        {"bias", JSON(_reflections.bias)},
        {"maxDistance", JSON(_reflections.maxDistance)},
        {"maxRoughness", JSON(_reflections.maxRoughness)},
        {"roughnessSpread", JSON(_reflections.roughnessSpread)}});
    return data;
}

std::shared_ptr<json::JsonNode> EnvironmentCaptureComponent::serializeReferences(const std::filesystem::path& base)
{
    return serialize(base);
}

void EnvironmentCaptureComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    deserializeCommon(data);
    json::ObjectReader reader(data);
    _globalIllumination = defaultGlobalIllumination;
    if (auto settings = reader.getObject("globalIllumination"))
    {
        _globalIllumination.enabled = settings->getBool("enabled").value_or(_globalIllumination.enabled);
        _globalIllumination.quality = static_cast<decltype(_globalIllumination.quality)>(
            settings->getInteger<uint32_t>("quality").value_or(uint32_t(_globalIllumination.quality)));
        _globalIllumination.sampleCount = settings->getInteger<uint32_t>("sampleCount").value_or(_globalIllumination.sampleCount);
        _globalIllumination.useBlueNoise = settings->getBool("useBlueNoise").value_or(_globalIllumination.useBlueNoise);
        _globalIllumination.useShadows = settings->getBool("useShadows").value_or(_globalIllumination.useShadows);
        _globalIllumination.shadowSamples = settings->getInteger<uint32_t>("shadowSamples").value_or(_globalIllumination.shadowSamples);
        _globalIllumination.bias = settings->getNumber("bias").value_or(_globalIllumination.bias);
        _globalIllumination.maxDistance = settings->getNumber("maxDistance").value_or(_globalIllumination.maxDistance);
        _globalIllumination.bounceCount = settings->getInteger<uint32_t>("bounceCount").value_or(_globalIllumination.bounceCount);
    }
    _reflections = defaultReflections;
    if (auto settings = reader.getObject("reflections"))
    {
        _reflections.enabled = settings->getBool("enabled").value_or(_reflections.enabled);
        _reflections.quality = static_cast<decltype(_reflections.quality)>(
            settings->getInteger<uint32_t>("quality").value_or(uint32_t(_reflections.quality)));
        _reflections.sampleCount = settings->getInteger<uint32_t>("sampleCount").value_or(_reflections.sampleCount);
        _reflections.useBlueNoise = settings->getBool("useBlueNoise").value_or(_reflections.useBlueNoise);
        _reflections.useShadows = settings->getBool("useShadows").value_or(_reflections.useShadows);
        _reflections.shadowSamples = settings->getInteger<uint32_t>("shadowSamples").value_or(_reflections.shadowSamples);
        _reflections.bias = settings->getNumber("bias").value_or(_reflections.bias);
        _reflections.maxDistance = settings->getNumber("maxDistance").value_or(_reflections.maxDistance);
        _reflections.maxRoughness = settings->getNumber("maxRoughness").value_or(_reflections.maxRoughness);
        _reflections.roughnessSpread = settings->getNumber("roughnessSpread").value_or(_reflections.roughnessSpread);
    }
    _asset = reader.getString("asset") == "faces" ? Asset::Faces : Asset::Panorama;
    _format = reader.getString("format") == "sdr" ? Format::SDR : Format::HDR;
    _directory = reader.getString("directory").value_or("");
    _baseName = reader.getString("baseName").value_or("environment");
    _faceSize = reader.getInteger<uint32_t>("faceSize").value_or(512);
    _nearPlane = reader.getNumber("nearPlane").value_or(0.1f);
    _farPlane = reader.getNumber("farPlane").value_or(1000.0f);
}

BG2E_SCENE_REGISTER_COMPONENT(EnvironmentCaptureComponent);

}
