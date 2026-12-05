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
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/utils/utils.hpp>

namespace bg2e::scene {

void EnvironmentCaptureComponent::loadResources(draw::Engine& engine, SceneLoadProgress*)
{
    _engine = &engine;
}

void EnvironmentCaptureComponent::exportAssets()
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
    draw::CubemapSceneRenderer<> capture;
    auto cube = capture.capture(*_engine, config, scene()->rootNode()->shared_from_this(),
        glm::vec3(ownerNode()->worldMatrix()[3]), _faceSize, _nearPlane, _farPlane);
    const bool hdr = _format == Format::HDR;
    const auto pixelFormat = hdr ? gpu::PixelFormat::R32G32B32A32_SFLOAT : gpu::PixelFormat::R8G8B8A8_UNORM;
    const char* suffixes[] = {"_px", "_nx", "_py", "_ny", "_pz", "_nz"};
    const bool faces = _asset == Asset::Faces;
    const auto staging = _directory / (".capture-" + utils::uniqueId());
    if (!std::filesystem::create_directory(staging))
    {
        throw std::runtime_error("Unable to create capture staging directory");
    }
    struct OutputFile {
        std::filesystem::path target, staged, backup;
        bool backedUp = false;
        bool published = false;
    };
    std::vector<OutputFile> files;
    try
    {
        for (unsigned i = 0; i < (faces ? 6u : 1u); ++i)
        {
            const auto name = _baseName + (faces ? suffixes[i] : "") + (hdr ? ".hdr" : ".png");
            const auto target = _directory / name;
            const auto status = std::filesystem::symlink_status(target);
            if (std::filesystem::exists(status) && !std::filesystem::is_regular_file(status))
            {
                throw std::runtime_error("Invalid capture target: " + target.string());
            }
            files.push_back({target, staging / name, staging / ("backup-" + std::to_string(i))});
            std::optional<gpu::CubemapFace> face;
            if (faces)
            {
                face = static_cast<gpu::CubemapFace>(i);
            }
            auto texture = draw::EquirectangularTextureGenerator::generate(*_engine, *cube, pixelFormat, 0, face);
            db::saveImage(files.back().staged, *texture);
        }
        for (auto& file : files)
        {
            if (std::filesystem::exists(file.target))
            {
                std::filesystem::rename(file.target, file.backup);
                file.backedUp = true;
            }
            std::filesystem::rename(file.staged, file.target);
            file.published = true;
        }
    }
    catch (...)
    {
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
        std::filesystem::remove_all(staging);
        throw;
    }
    std::filesystem::remove_all(staging);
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
