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

#include <bg2e/scene/Component.hpp>
#include <bg2e/draw/pipeline/RTGlobalIllumination.hpp>
#include <bg2e/draw/pipeline/RTReflections.hpp>

namespace bg2e::scene {

// Advance between frames on the graphics thread. Present progress before advancing
// again. While waiting for the GPU, poll without acquiring a presentation frame.
class BG2E_API EnvironmentExport {
  public:
    enum class Step { Present, WaitingForGpu, Complete };
    virtual ~EnvironmentExport() = default;
    virtual Step advance() = 0;
    virtual const std::string& message() const = 0;
    virtual float progress() const = 0;
};

class BG2E_API EnvironmentCaptureComponent : public Component {
  public:
    BG2E_COMPONENT_TYPE_NAME("EnvironmentCapture");
    enum class Asset { Panorama, Faces };
    enum class Format { HDR, SDR };

    Asset asset() const
    {
        return _asset;
    }
    void setAsset(Asset value)
    {
        _asset = value;
    }
    Format format() const
    {
        return _format;
    }
    void setFormat(Format value)
    {
        _format = value;
    }
    std::filesystem::path directory() const
    {
        return _directory;
    }
    void setDirectory(std::filesystem::path value)
    {
        _directory = value;
    }
    std::string baseName() const
    {
        return _baseName;
    }
    void setBaseName(std::string value)
    {
        _baseName = value;
    }
    uint32_t faceSize() const
    {
        return _faceSize;
    }
    void setFaceSize(uint32_t value)
    {
        _faceSize = value;
    }
    float nearPlane() const
    {
        return _nearPlane;
    }
    void setNearPlane(float value)
    {
        _nearPlane = value;
    }
    float farPlane() const
    {
        return _farPlane;
    }
    void setFarPlane(float value)
    {
        _farPlane = value;
    }

    const draw::pipeline::RTGISettings& globalIllumination() const
    {
        return _globalIllumination;
    }
    draw::pipeline::RTGISettings& editGlobalIllumination()
    {
        return _globalIllumination;
    }

    const draw::pipeline::RTReflectionSettings& reflections() const
    {
        return _reflections;
    }
    draw::pipeline::RTReflectionSettings& editReflections()
    {
        return _reflections;
    }

    std::unique_ptr<EnvironmentExport> beginExport();
    void exportAssets();
    void loadResources(draw::Engine& engine, SceneLoadProgress* progress = nullptr) override;
    std::shared_ptr<Component> clone() const override;

    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

  private:
    static constexpr draw::pipeline::RTGISettings defaultGlobalIllumination{
        .quality = draw::pipeline::RTGIQuality::Low, .sampleCount = 4, .bounceCount = 4};
    static constexpr draw::pipeline::RTReflectionSettings defaultReflections{
        .quality = draw::pipeline::RTReflectionQuality::Medium};

    draw::pipeline::RTGISettings _globalIllumination = defaultGlobalIllumination;
    draw::pipeline::RTReflectionSettings _reflections = defaultReflections;
    draw::Engine* _engine = nullptr;
    Asset _asset = Asset::Panorama;
    Format _format = Format::HDR;
    std::filesystem::path _directory = {};
    std::string _baseName = "environment";
    uint32_t _faceSize = 512;
    float _nearPlane = 0.1f;
    float _farPlane = 1000.0f;
};

}
