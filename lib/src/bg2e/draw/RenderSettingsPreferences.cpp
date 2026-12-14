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

#include <bg2e/draw/RenderSettingsPreferences.hpp>
#include <bg2e/draw/GraphicsQualityPresets.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/draw/FsrUpscaler.hpp>
#include <bg2e/reflection/Builder.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/LightComponent.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <algorithm>
#include <charconv>
#include <typeinfo>
#include <mutex>
#include <stdexcept>
#include <iostream>

namespace bg2e::draw {
namespace {
using reflection::TypeInfoBuilder;
using reflection::TypeRegistry;
using Final = pipeline::FinalLayer;
using Shadows = pipeline::SoftShadowPass;
using Generation = environment::GenerationSettings;
using Environment = scene::EnvironmentComponent;
using Skybox = environment::SkyboxRenderer;
constexpr auto RendererIdentity = "bg2e.draw.deferred.v1";

reflection::TypeInfo finalSettingsType()
{
    TypeInfoBuilder<Final> final("bg2e.draw.final.v1");
    final.property("exposure", &Final::exposure, &Final::setExposure).category("Color").range(-32, 32);
    final.property("contrast", &Final::contrast, &Final::setContrast).category("Color").range(0, 10);
    final.property("brightness", &Final::brightness, &Final::setBrightness).category("Color").range(-1, 1);
    final.property("gamma", &Final::gamma, &Final::setGamma).category("Color").range(0.1, 8);
    final.accessor<bool>("bloomEnabled", [](const Final& o)
    {
        return o.bloom.enabled;
    }, [](Final& o, bool value)
    {
        auto proposed = o.bloom;
        proposed.enabled = value;
        proposed.validate();
        o.bloom = proposed;
    }).category("Bloom").displayName("Enabled");
    final.accessor<float>("bloomIntensity", [](const Final& o)
    {
        return o.bloom.intensity;
    }, [](Final& o, float value)
    {
        auto proposed = o.bloom;
        proposed.intensity = value;
        proposed.validate();
        o.bloom = proposed;
    }).category("Bloom").displayName("Intensity").range(0, 10);
    final.accessor<float>("bloomThreshold", [](const Final& o)
    {
        return o.bloom.threshold;
    }, [](Final& o, float value)
    {
        auto proposed = o.bloom;
        proposed.threshold = value;
        proposed.validate();
        o.bloom = proposed;
    }).category("Bloom").displayName("Threshold (max RGB, linear)").range(0, 65504);
    final.accessor<float>("bloomScatter", [](const Final& o)
    {
        return o.bloom.scatter;
    }, [](Final& o, float value)
    {
        auto proposed = o.bloom;
        proposed.scatter = value;
        proposed.validate();
        o.bloom = proposed;
    }).category("Bloom").displayName("Scatter").range(0, 1);
    final.accessor<uint32_t>("bloomLevels", [](const Final& o)
    {
        return o.bloom.levels;
    }, [](Final& o, uint32_t value)
    {
        auto proposed = o.bloom;
        proposed.levels = value;
        proposed.validate();
        o.bloom = proposed;
    }).category("Bloom").displayName("Pyramid levels").range(1, 8);
    final.accessor<pipeline::BloomResolution>("bloomResolution", [](const Final& o)
    {
        return o.bloom.resolution;
    }, [](Final& o, pipeline::BloomResolution value)
    {
        auto proposed = o.bloom;
        proposed.resolution = value;
        proposed.validate();
        o.bloom = proposed;
    }).category("Bloom").displayName("Initial resolution").enumValue("Half", pipeline::BloomResolution::Half).enumValue("Quarter", pipeline::BloomResolution::Quarter);
    final.property("bloomAvailable", &Final::bloomAvailable).category("Capabilities");
    final.property("bloomStatus", &Final::bloomStatus).category("Capabilities");
    auto debug = final.property("debugView", &Final::debugView, &Final::setDebugView).category("Debug");
    const char* labels[] = {"Final", "Albedo", "Normal and emission", "Material", "Fresnel flags",
        "Sheen and refraction", "Baked multiplier", "Depth", "Raw HDR (no color processing)"};
    for (int64_t i = 0; i < 9; ++i)
    {
        debug.enumValue(labels[i], i);
    }
    return final.build();
}

void registerTypes()
{
    static std::once_flag once;
    std::call_once(once, []
    {
        using Lighting = pipeline::DeferredLayer;
        TypeInfoBuilder<Lighting> lighting("bg2e.draw.lighting.v1");
        lighting.property("debugView", &Lighting::debugView, &Lighting::setDebugView).category("Diagnostics")
            .enumValue("Final lighting", 0).enumValue("Unlit albedo", 1).enumValue("Direct light only", 2)
            .enumValue("Indirect lighting", 3).enumValue("Emission only", 4).enumValue("Nonfinite values (magenta)", 5)
            .enumValue("IBL irradiance sample", 6).enumValue("IBL prefiltered sample", 7)
            .enumValue("IBL BRDF LUT sample", 8).enumValue("Ambient occlusion", 9).enumValue("Baked multiplier", 10)
            .enumValue("Ray visibility",11).enumValue("Diffuse GI signal",12)
            .enumValue("Reflected radiance signal",13).enumValue("Reflection confidence",14);
        TypeRegistry::get().registerType(lighting.build());
        TypeRegistry::get().registerType(finalSettingsType());

        TypeInfoBuilder<Shadows> shadows("bg2e.draw.shadows.v1");
        shadows.accessor<bool>("enabled", [](const Shadows& o)
        {
            return o.settings().enabled;
        },
            [](Shadows& o, bool v)
        {
            o.settings().enabled = v;
        }).category("Shadows");
        shadows.accessor<float>("bias", [](const Shadows& o)
        {
            return o.settings().bias;
        },
            [](Shadows& o, float v)
        {
            o.settings().bias = v;
        }).category("Shadows").range(0.000001f, 1000);
        shadows.accessor<float>("directionalDistance", [](const Shadows& o)
        {
            return o.settings().directionalDistance;
        },
            [](Shadows& o, float v)
        {
            o.settings().directionalDistance = v;
        }).category("Shadows").range(0.001, 1e9);
        shadows.accessor<uint32_t>("maxSamples", [](const Shadows& o)
        {
            return o.settings().maxSamples;
        },
            [](Shadows& o, uint32_t v)
        {
            o.settings().maxSamples = v;
        }).category("Shadows").range(1, pipeline::MaxShadowSamples);
        shadows.property("available", &Shadows::available).category("Capabilities");
        shadows.property("sceneSupported", &Shadows::sceneSupported).category("Capabilities");
        shadows.property("status", &Shadows::status).category("Capabilities");
        shadows.accessor<uint32_t>("alphaTextureLimit", [](const Shadows& o)
        {
            return o.alphaTextureCapacity();
        })
            .category("Capabilities");
        TypeRegistry::get().registerType(shadows.build());

        TypeInfoBuilder<Skybox> skybox("bg2e.draw.skybox.v1");
        skybox.property("exposure", &Skybox::exposure, &Skybox::setExposure).category("Sky").range(-32, 32);
        TypeRegistry::get().registerType(skybox.build());

        TypeInfoBuilder<Environment> env("bg2e.draw.environment.v1");
        env.accessor<std::string>("source", [](const Environment& o)
        {
            return o.environmentImage();
        },
            [](Environment& o, const std::string& v)
        {
            o.setEnvironmentImage(v);
        })
             .category("Environment").resource("image", {".hdr", ".jpg", ".jpeg", ".png", ".bmp", ".tga"});
        env.property("skyboxBlur", &Environment::skyboxBlur, &Environment::setSkyboxBlur).category("Sky").range(0, 1);
        env.property("skyboxVisible", &Environment::skyboxVisible, &Environment::setSkyboxVisible).category("Sky");
        TypeRegistry::get().registerType(env.build());

        TypeInfoBuilder<base::Light> light("bg2e.draw.light.v1");
        light.property("color", &base::Light::color, &base::Light::setColor).category("Light").range(0, 1);
        light.property("intensity", &base::Light::intensity, &base::Light::setIntensity).category("Light").min(0);
        light.property("type", &base::Light::type, &base::Light::setType).category("Light")
            .enumValue("Omni", base::Light::TypeOmni).enumValue("Spot", base::Light::TypeSpot)
            .enumValue("Directional", base::Light::TypeDirectional).enumValue("Sun", base::Light::TypeSun)
            .enumValue("Disabled", base::Light::TypeDisabled);
        light.property("solarSize", &base::Light::solarSize, &base::Light::setSolarSize)
            .displayName("Solar Size").category("Sun").min(0.001).drag().step(0.01);
        light.property("solarDistanceMillionKm", &base::Light::solarDistanceMillionKm, &base::Light::setSolarDistanceMillionKm)
            .displayName("Solar Distance (million km)").category("Sun").min(0.000001).drag().step(0.1);
        light.property("spotAngle", &base::Light::spotAngle, &base::Light::setSpotAngle).category("Spot").range(0, 90);
        light.property("spotCutoff", &base::Light::spotCutoff, &base::Light::setSpotCutoff).category("Spot").range(0, 90);
        light.property("affectsReflections", &base::Light::affectsReflections, &base::Light::setAffectsReflections).category("Light");
        light.property("castShadows", &base::Light::castShadows, &base::Light::setCastShadows).category("Shadows");
        light.property("sourceSize", &base::Light::sourceSize, &base::Light::setSourceSize).category("Shadows").min(0);
        light.property("shadowSamples", &base::Light::shadowSamples, &base::Light::setShadowSamples)
            .category("Shadows").range(0, pipeline::MaxShadowSamples);
        TypeRegistry::get().registerType(light.build());

        TypeInfoBuilder<Generation> generation("bg2e.draw.environment.generation.v1");
        generation.accessor<uint32_t>("size", [](const Generation& o)
        {
            return o.size;
        },
            [](Generation& o, uint32_t v)
        {
            o.size = v;
        }).category("Generation").min(1);
        generation.accessor<uint32_t>("mipLevels", [](const Generation& o)
        {
            return o.mipLevels;
        },
            [](Generation& o, uint32_t v)
        {
            o.mipLevels = v;
        }).category("Generation").range(0, 32);
        generation.accessor<uint32_t>("samples", [](const Generation& o)
        {
            return o.samples;
        },
            [](Generation& o, uint32_t v)
        {
            o.samples = v;
        }).category("Generation").range(1, 4096);
        TypeRegistry::get().registerType(generation.build());

        TypeInfoBuilder<RendererDeferred> renderer("bg2e.draw.renderer.deferred.v1");
        renderer.property("inspectOpaqueLayer", &RendererDeferred::inspectOpaqueLayer, &RendererDeferred::setInspectOpaqueLayer).category("Diagnostics");
        renderer.property("temporalSurfaceEnabled", &RendererDeferred::temporalSurfaceEnabled, &RendererDeferred::setTemporalSurfaceEnabled).category("Diagnostics");
        renderer.property("temporalDiagnosticView", &RendererDeferred::temporalDiagnosticView, &RendererDeferred::setTemporalDiagnosticView)
            .category("Diagnostics").enumValue("Off",0).enumValue("Surface tokens",1).enumValue("Local history / rejection",2)
            .enumValue("Motion (32 pixels per half-range)",3).enumValue("Expected previous position",4).enumValue("Expected previous normal",5)
            .enumValue("Current sample weight",6).enumValue("Signal reactivity",7).enumValue("Variance",8).enumValue("Effective history count / limit",9);
        renderer.property("temporalDiagnosticSignal", &RendererDeferred::temporalDiagnosticSignal, &RendererDeferred::setTemporalDiagnosticSignal)
            .category("Diagnostics").enumValue("Visibility",0).enumValue("Diffuse radiance",1).enumValue("Reflected radiance",2);
        // Keep the existing text setting: 0 is opaque, any nonzero value selects shared transparent layer 1.
        renderer.accessor<std::string>("temporalDiagnosticLayer", [](const RendererDeferred& o)
        {
            return std::to_string(o.temporalDiagnosticLayer());
        }, [](RendererDeferred& o, const std::string& value)
        {
            uint64_t layer = 0;
            const auto result = std::from_chars(value.data(),value.data()+value.size(),layer);
            if (value.empty() || result.ec != std::errc{} || result.ptr != value.data()+value.size())
            {
                throw std::invalid_argument("Temporal diagnostic layer must be an unsigned 64-bit decimal integer");
            }
            o.setTemporalDiagnosticLayer(layer);
        }).category("Diagnostics");
        renderer.property("temporalDiagnosticsAvailable", &RendererDeferred::temporalDiagnosticsAvailable).category("Capabilities");
        renderer.property("temporalAdaptiveDiagnosticsAvailable", &RendererDeferred::temporalAdaptiveDiagnosticsAvailable).category("Capabilities");
        renderer.property("temporalSurfaceDiagnosticsAvailable", &RendererDeferred::temporalSurfaceDiagnosticsAvailable).category("Capabilities");
        renderer.property("temporalSurfaceAvailable", &RendererDeferred::temporalSurfaceAvailable).category("Capabilities");
        renderer.property("temporalSurfaceStatus", &RendererDeferred::temporalSurfaceStatus).category("Capabilities");
        renderer.property("queryGraphSelected", &RendererDeferred::usesQueryShadows).category("Capabilities");
        renderer.property("indirectLighting", &RendererDeferred::indirectLightingMode, &RendererDeferred::setIndirectLightingMode)
            .category("Indirect lighting").enumValue("IBL",0).enumValue("AO",1).enumValue("GI",2);
        renderer.property("aoGraphSelected", &RendererDeferred::usesAmbientOcclusion).category("Capabilities");
        renderer.property("giGraphSelected", &RendererDeferred::usesGlobalIllumination).category("Capabilities");
        renderer.property("reflectionGraphSelected", &RendererDeferred::usesReflections).category("Capabilities");
        renderer.property("noiseStatus", &RendererDeferred::noiseStatus).category("Capabilities");
        renderer.property("environmentError", &RendererDeferred::environmentError).category("Environment");
        renderer.property("initializationWarnings", &RendererDeferred::initializationWarnings).category("Capabilities");
        TypeRegistry::get().registerType(renderer.build());
    });
}

SettingsTarget target(std::string id, const std::string& type, void* instance, std::shared_ptr<void> owner = {})
{
    SettingsTarget result;
    result.id = std::move(id);
    result.type = *TypeRegistry::get().type(type); // Instance copy; never edit the registry.
    result.instance = instance;
    result.owner = std::move(owner);
    return result;
}

void bindScene(SettingsCatalog& catalog, RendererDeferred& renderer, const std::shared_ptr<scene::Node>& node,
    bool& environmentBound)
{
    if (!node || !node->enabled())
    {
        return;
    }
    if (auto component = node->environment(); component && !environmentBound)
    {
        environmentBound = true;
        auto entry = target("environment/" + node->identifier(), "bg2e.draw.environment.v1", component,
            component->shared_from_this());
        entry.available = [&renderer](const std::string&)
        {
            return renderer.environmentGenerator() != nullptr;
        };
        catalog.add(std::move(entry));
    }
    if (auto component = node->light())
    {
        auto* light = &component->light();
        auto entry = target("light/" + node->identifier(), "bg2e.draw.light.v1", light, component->shared_from_this());
        entry.available = [light](const std::string& property)
        {
            if (property == "spotAngle" || property == "spotCutoff")
            {
                return light->type() == base::Light::TypeSpot;
            }
            return true;
        };
        catalog.add(std::move(entry));
    }
    for (const auto& child : node->children())
    {
        bindScene(catalog, renderer, child, environmentBound);
    }
}

void bindGeneration(SettingsCatalog& catalog, environment::EnvironmentGenerator& generator)
{
    const auto& config = generator.configuration();
    const std::pair<const char*, std::shared_ptr<environment::CubemapRenderer>> tools[] = {
        {"sphere", config.sphere}, {"defaultSky", config.defaultSky}, {"irradiance", config.irradiance},
        {"specular", config.specular}, {"brdf", config.brdf}};
    for (const auto& [role, tool] : tools)
    {
        if (!tool)
        {
            continue;
        }
        auto entry = target(std::string("environment.generator.") + role,
            "bg2e.draw.environment.generation.v1", &tool->settings(), tool);
        const bool singleMip = std::string(role) == "irradiance" || std::string(role) == "brdf";
        // Use the selected output's actual device limit, not a backend-wide guess.
        if (generator.resources() && generator.resources()->sky)
        {
            for (auto& property : entry.type.properties)
            {
                if (property.name == "size")
                {
                    property.metadata.max = generator.resources()->sky->device()->renderingCapabilities().maxImageDimension2D;
                }
                if (singleMip && property.name == "mipLevels")
                {
                    property.metadata.min = 1;
                    property.metadata.max = 1;
                }
            }
        }
        entry.validate = [singleMip](const std::map<std::string, std::any>& values)
        {
            const auto size = std::any_cast<uint32_t>(values.at("size"));
            const auto mips = std::any_cast<uint32_t>(values.at("mipLevels"));
            uint32_t fullChain = 0;
            for (auto n = size; n; n >>= 1)
            {
                ++fullChain;
            }
            if ((singleMip && mips != 1) || mips > fullChain)
            {
                throw std::invalid_argument("Mip count is incompatible with generation size/kind");
            }
        };
        entry.changed = [&generator]
        {
            generator.requestRebuild();
        };
        catalog.add(std::move(entry));
    }
}

SettingsResult failure(const char* code, const std::string& message)
{
    SettingsResult result;
    result.issues.push_back({code, "", message});
    return result;
}

std::string hexEncode(const std::string& input)
{
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(input.size() * 2);
    for (unsigned char c : input)
    {
        result += digits[c >> 4];
        result += digits[c & 15];
    }
    return result;
}

std::string hexDecode(const std::string& input)
{
    if (input.size() % 2)
    {
        throw std::invalid_argument("Malformed persisted settings encoding");
    }
    auto digit = [](char c) -> unsigned
    {
        const std::string digits = "0123456789abcdef";
        const auto pos = digits.find(c);
        if (pos == std::string::npos)
        {
            throw std::invalid_argument("Malformed persisted settings encoding");
        }
        return unsigned(pos);
    };
    std::string result;
    for (size_t i = 0; i < input.size(); i += 2)
    {
        result += char((digit(input[i]) << 4) | digit(input[i + 1]));
    }
    return result;
}

constexpr size_t MediumQualityPresetIndex = 1;

const GraphicsQualityPreset& defaultQualityPreset()
{
    return graphicsQualityPresets[MediumQualityPresetIndex];
}

std::vector<SettingChange> qualityPresetChanges(const SettingsCatalog& catalog,
    const GraphicsQualityPreset& preset, bool allowNativeResolution)
{
    const auto descriptors = catalog.properties();
    std::vector<SettingChange> changes;
    for (const auto& setting : preset.settings)
    {
        const auto found = std::find_if(descriptors.begin(), descriptors.end(), [&](const auto& descriptor)
        {
            return descriptor.handle.component == setting.component && descriptor.property.name == setting.property;
        });
        if (found != descriptors.end() && !found->property.isReadOnly())
        {
            changes.push_back({found->handle, std::visit([](auto value) -> std::any
            {
                return value;
            }, setting.value)});
        }
    }
    const auto method = std::find_if(descriptors.begin(), descriptors.end(), [](const auto& descriptor)
    {
        return descriptor.handle.component == "upscaling" && descriptor.property.name == "method" &&
            !descriptor.property.isReadOnly();
    });
    if (method != descriptors.end())
    {
        const auto& options = method->property.metadata.enumOptions;
        const auto supported = std::find_if(preset.upscaleMethods.begin(), preset.upscaleMethods.end(), [&](auto candidate)
        {
            return std::any_of(options.begin(), options.end(), [&](const auto& option)
            {
                return option.second == candidate;
            });
        });
        if (supported == preset.upscaleMethods.end() && !allowNativeResolution)
        {
            throw std::invalid_argument("This device supports neither MetalFX nor FSR.");
        }
        const auto native = static_cast<int64_t>(RendererDeferred::UpscaleMethod::None);
        changes.push_back({method->handle, supported == preset.upscaleMethods.end() ? native : *supported});
    }
    return changes;
}

void excludeSceneSettings(json::JsonNode& document)
{
    auto componentsNode = document.objectValue().at("components");
    if (!componentsNode)
    {
        throw std::invalid_argument("Missing settings components");
    }
    auto& components = componentsNode->listValue();
    std::erase_if(components, [](const auto& component)
    {
        if (!component)
        {
            throw std::invalid_argument("Missing settings component");
        }
        auto idNode = component->objectValue().at("id");
        if (!idNode)
        {
            throw std::invalid_argument("Missing settings component identity");
        }
        const auto& id = idNode->stringValue();
        return id.starts_with("environment/") || id.starts_with("light/");
    });
}
}

RenderSettingsPreferences::RenderSettingsPreferences(app::Preferences* persistence, std::string key)
    : _persistence(persistence), _key(std::move(key))
{
    if (_key.empty())
    {
        throw std::invalid_argument("Settings persistence requires a key");
    }
}

SettingsCatalog& RenderSettingsPreferences::catalog()
{
    return _catalog;
}
const SettingsCatalog& RenderSettingsPreferences::catalog() const
{
    return _catalog;
}

void RenderSettingsPreferences::clear()
{
    _catalog.reset();
    _rendererGeneration = 0;
    _boundedFinal.reset();
    _boundedFinalCatalogGeneration = 0;
}

void RenderSettingsPreferences::bind(Renderer& renderer, std::shared_ptr<scene::Node> root, ExtendCatalog extensions)
{
    clear();
    registerTypes();
    try
    {
        if (auto* deferred = dynamic_cast<RendererDeferred*>(&renderer))
        {
            _catalog.reset(RendererIdentity);
            _catalog.add(target("renderer", "bg2e.draw.renderer.deferred.v1", deferred));
            TypeInfoBuilder<RendererDeferred> upscale("bg2e.draw.upscaling.v1");
            auto method = upscale.property("method", &RendererDeferred::upscaleMethod, &RendererDeferred::setUpscaleMethod)
                .displayName("Upscale").enumValue("None", RendererDeferred::UpscaleMethod::None);
            if (deferred->supportsUpscaleMethod(RendererDeferred::UpscaleMethod::FSR))
            {
                method.enumValue("FSR", RendererDeferred::UpscaleMethod::FSR);
            }
            if (deferred->supportsUpscaleMethod(RendererDeferred::UpscaleMethod::MetalFXSpatial))
            {
                method.enumValue("MetalFX Spatial", RendererDeferred::UpscaleMethod::MetalFXSpatial);
            }
            if (deferred->supportsUpscaleMethod(RendererDeferred::UpscaleMethod::MetalFXTemporal))
            {
                method.enumValue("MetalFX Temporal", RendererDeferred::UpscaleMethod::MetalFXTemporal);
            }
            upscale.property("mode", &RendererDeferred::upscaleMode, &RendererDeferred::setUpscaleMode)
                .displayName("Mode").enumValue("Native (AA)", RendererDeferred::UpscaleMode::Native)
                .enumValue("Quality (60%)", RendererDeferred::UpscaleMode::Quality)
                .enumValue("Balanced (55%)", RendererDeferred::UpscaleMode::Balanced)
                .enumValue("Performance (50%)", RendererDeferred::UpscaleMode::Performance)
                .enumValue("Ultra Performance (35%)", RendererDeferred::UpscaleMode::UltraPerformance);
            _catalog.add({"upscaling", upscale.build(), deferred, {}, {}, {}, {}});
            if (auto implementation = deferred->upscaler())
            {
                auto capabilities = implementation->settingsType();
                std::erase_if(capabilities.properties, [](const auto& property)
                {
                    return property.metadata.category != "Capabilities";
                });
                _catalog.add({"upscaler/" + implementation->identifier(), capabilities,
                    dynamic_cast<void*>(implementation.get()), implementation, {}, {}, {}});
            }
            for (const auto& selection : renderer.configuration().layers)
            {
                if (auto lighting = std::dynamic_pointer_cast<pipeline::DeferredLayer>(selection.layer))
                {
                    _catalog.add(target("lighting", "bg2e.draw.lighting.v1", lighting.get(), lighting));
                }
                if (auto final = std::dynamic_pointer_cast<Final>(selection.layer))
                {
                    auto entry = target("final", "bg2e.draw.final.v1", final.get(), final);
                    entry.available = [final](const std::string& property)
                    {
                        return !property.starts_with("bloom") || property == "bloomAvailable" ||
                            property == "bloomStatus" || final->bloomAvailable();
                    };
                    const auto* finalPointer = final.get();
                    if (!extensions && typeid(renderer) == typeid(RendererDeferred) &&
                        typeid(*finalPointer) == typeid(Final))
                    {
                        entry.type = finalSettingsType();
                        _boundedFinal = final;
                    }
                    _catalog.add(std::move(entry));
                }
                if (auto skybox = std::dynamic_pointer_cast<Skybox>(selection.layer))
                {
                    _catalog.add(target("skybox", "bg2e.draw.skybox.v1", skybox.get(), skybox));
                }
            }
            if (auto shadows = deferred->softShadows())
            {
                auto entry = target("shadows", "bg2e.draw.shadows.v1", shadows.get(), shadows);
                entry.validate = [](const std::map<std::string, std::any>& values)
                {
                    if (std::any_cast<float>(values.at("directionalDistance")) <= 2 * std::any_cast<float>(values.at("bias")))
                    {
                        throw std::invalid_argument("Directional shadow distance must exceed twice the bias");
                    }
                };
                _catalog.add(std::move(entry));
            }
            // Writable requested values remain serializable on unsupported devices.
            // Each injected component supplies both its metadata and matching base address.
            auto addEffect = [&](const std::string& id, const auto& effect, const std::string& distance = {})
            {
                if (!effect)
                {
                    return;
                }
                SettingsTarget entry{id,effect->settingsType(),effect->settingsInstance(),effect,{},{},{}};
                entry.changed = [deferred]
                {
                    deferred->invalidateHistories();
                };
                if (!distance.empty())
                {
                    entry.validate = [distance](const std::map<std::string,std::any>& values)
                    {
                        // Replacement metadata can define a different public property set.
                        if (values.contains(distance) && values.contains("bias") &&
                            std::any_cast<float>(values.at(distance)) <= 2*std::any_cast<float>(values.at("bias")))
                        {
                            throw std::invalid_argument("Effect distance must exceed twice its ray bias");
                        }
                    };
                }
                if (id == "temporal")
                {
                    entry.validate = [](const std::map<std::string,std::any>& values)
                    {
                        // Injected metadata can expose a smaller or different contract.
                        if (values.contains("adaptiveEnabled") && values.contains("minCurrentWeight") &&
                            values.contains("reactiveCurrentWeight") && values.contains("historyClipSigma"))
                        {
                            pipeline::TemporalAccumulator::validateAdaptiveSettings(
                                std::any_cast<bool>(values.at("adaptiveEnabled")),std::any_cast<float>(values.at("minCurrentWeight")),
                                std::any_cast<float>(values.at("reactiveCurrentWeight")),std::any_cast<float>(values.at("historyClipSigma")));
                        }
                    };
                }
                _catalog.add(std::move(entry));
            };
            addEffect("ambientOcclusion",deferred->ambientOcclusion(),"radius");
            addEffect("globalIllumination",deferred->globalIllumination(),"maxDistance");
            addEffect("reflections",deferred->reflections(),"maxDistance");
            addEffect("temporal",deferred->temporal());
            addEffect("denoise",deferred->denoise());

            if (auto generator = deferred->environmentGenerator())
            {
                bindGeneration(_catalog, *generator);
            }
            bool environmentBound = false;
            auto* ownerScene = root ? root->sceneRoot()->scene() : nullptr;
            if (ownerScene && ownerScene->hasExplicitMainEnvironment())
            {
                environmentBound = true; // Explicit nullptr must not bind an ignored component.
                if (auto* component = ownerScene->mainEnvironment())
                {
                    auto entry = target("environment/" + component->ownerNode()->identifier(),
                        "bg2e.draw.environment.v1", component, component->shared_from_this());
                    entry.available = [deferred](const std::string&)
                    {
                        return deferred->environmentGenerator() != nullptr;
                    };
                    _catalog.add(std::move(entry));
                }
            }
            bindScene(_catalog, *deferred, root, environmentBound);
        }
        if (extensions)
        {
            extensions(renderer, _catalog);
        }
        if (!_boundedFinal.expired())
        {
            _boundedFinalCatalogGeneration = _catalog.generation();
        }
        if (_catalog.rendererId().empty())
        {
            throw std::invalid_argument("Custom renderers require a catalog extension with a stable renderer identity");
        }
        if (_persistence && !_rendererDefaults.contains(_catalog.rendererId()))
        {
            // Capture the configured renderer before loading user preferences.
            // A later scene rebind must retain this baseline.
            auto defaults = SettingsCodec::serialize(_catalog);
            excludeSceneSettings(*defaults);
            _rendererDefaults.emplace(_catalog.rendererId(), std::move(defaults));
        }
    }
    catch (...)
    {
        clear();
        throw;
    }
}

void RenderSettingsPreferences::connect(const std::shared_ptr<DefaultRenderLoopDelegate>& delegate, ExtendCatalog extensions)
{
    if (!delegate || !_delegate.expired())
    {
        throw std::logic_error("Settings facade requires one delegate connection");
    }
    const std::weak_ptr<RenderSettingsPreferences> self = shared_from_this();
    const std::weak_ptr<DefaultRenderLoopDelegate> weakDelegate = delegate;
    delegate->setRendererChangeCallbacks([self]
    {
        if (auto owner = self.lock())
        {
            owner->clear();
        }
    }, [self, weakDelegate, extensions](Renderer& renderer, uint64_t generation)
    {
        if (auto owner = self.lock())
        {
            if (auto loop = weakDelegate.lock())
            {
                owner->bind(renderer, loop->scene(), extensions);
                owner->_rendererGeneration = generation;
                if (owner->_automaticPersistence && !owner->_restored)
                {
                    owner->_restored = true;
                    const auto result = owner->_useDefaultQualityPreset && !owner->hasStoredSettings()
                        ? owner->_catalog.apply(qualityPresetChanges(owner->_catalog, defaultQualityPreset(), true))
                        : owner->restore(nullptr, UnknownSettingPolicy::SkipUnknownOrUnavailable);
                    for (const auto& issue : result.issues)
                    {
                        std::cerr << "WARN: Could not load graphics preferences: " << issue.message << std::endl;
                    }
                }
            }
        }
    });
    _delegate = delegate;
}

void RenderSettingsPreferences::queueSet(SettingHandle handle, std::any value, Completion completion,
    SettingsUpdateSynchronization synchronization)
{
    auto plan = SettingsCodec::prepare(_catalog, {{handle, value}});
    auto delegate = _delegate.lock();
    auto target = _boundedFinal.lock();
    std::optional<FinalColorProperty> property;
    if (handle.property == "exposure")
    {
        property = FinalColorProperty::Exposure;
    }
    else if (handle.property == "contrast")
    {
        property = FinalColorProperty::Contrast;
    }
    else if (handle.property == "brightness")
    {
        property = FinalColorProperty::Brightness;
    }
    else if (handle.property == "gamma")
    {
        property = FinalColorProperty::Gamma;
    }
    const auto* number = std::any_cast<float>(&value);
    const auto* renderer = delegate ? delegate->renderer() : nullptr;
    if ((!completion || synchronization == SettingsUpdateSynchronization::ValueOnlyNotification) &&
        plan.result().valid() && delegate && target && property && number && handle.component == "final" &&
        _boundedFinalCatalogGeneration == _catalog.generation() && renderer &&
        renderer->configuration().layers.size() > 2 && renderer->configuration().layers[2].layer == target)
    {
        const std::weak_ptr<RenderSettingsPreferences> self = shared_from_this();
        const auto catalogGeneration = _catalog.generation();
        const bool queued = delegate->enqueueFinalColorUpdate(_rendererGeneration, *property, *number,
            [self, completion, catalogGeneration](ValueUpdateResult status)
        {
            auto owner = self.lock();
            SettingsResult result;
            if (!owner)
            {
                result = failure("target_expired", "Settings facade no longer exists");
            }
            else if (owner->_catalog.generation() != catalogGeneration)
            {
                result = failure("stale_catalog", "Settings targets changed after validation");
            }
            else if (status == ValueUpdateResult::Stale)
            {
                result = failure("stale_renderer", "Renderer was replaced or rebound before the settings update");
            }
            else
            {
                result.applied = true;
                if (owner->_automaticPersistence)
                {
                    try
                    {
                        owner->persist();
                    }
                    catch (const std::exception& error)
                    {
                        result.issues.push_back({"persistence_failed", "", error.what()});
                    }
                }
            }
            if (completion)
            {
                completion(std::move(result));
            }
        }, [self, catalogGeneration]
        {
            auto owner = self.lock();
            return owner && owner->_catalog.generation() == catalogGeneration;
        });
        if (queued)
        {
            return;
        }
    }
    enqueue(std::move(plan), std::move(completion));
}

void RenderSettingsPreferences::queueImport(const json::JsonNode& document, UnknownSettingPolicy policy, Completion completion)
{
    enqueue(SettingsCodec::validate(document, _catalog, policy), std::move(completion));
}

void RenderSettingsPreferences::onSceneEdits(SceneEdits handler)
{
    _sceneEdits = std::move(handler);
}


void RenderSettingsPreferences::enqueue(SettingsImport plan, Completion completion, bool persistOnSuccess)
{
    if (!plan.result().valid())
    {
        if (completion)
        {
            completion(plan.result());
        }
        return;
    }
    const auto sceneSetting = [](const auto& change)
    {
        return change.handle.component.starts_with("environment/") || change.handle.component.starts_with("light/");
    };
    if (_sceneEdits && std::any_of(plan.changes().begin(), plan.changes().end(), sceneSetting))
    {
        if (!std::all_of(plan.changes().begin(), plan.changes().end(), sceneSetting))
        {
            if (completion)
            {
                completion(failure("mixed_scene_preferences", "Import authored scene settings separately from renderer preferences"));
            }
            return;
        }
        _sceneEdits(plan.changes(), std::move(completion));
        return;
    }
    auto delegate = _delegate.lock();
    if (!delegate)
    {
        if (completion)
        {
            completion(failure("no_delegate", "Queued settings require a connected live delegate"));
        }
        return;
    }
    // Built-in bloom settings affect only post-reconstruction CPU parameters.
    // Pyramid replacements retire per slot; no device drain or history reset is needed.
    const bool bloomOnly = !_boundedFinal.expired() && _boundedFinalCatalogGeneration == _catalog.generation() &&
        !plan.changes().empty() && std::all_of(plan.changes().begin(), plan.changes().end(), [](const auto& change)
    {
        const auto& property = change.handle.property;
        return change.handle.component == "final" && (property == "bloomEnabled" || property == "bloomIntensity" ||
            property == "bloomThreshold" || property == "bloomScatter" || property == "bloomLevels" || property == "bloomResolution");
    });
    const std::weak_ptr<RenderSettingsPreferences> self = shared_from_this();
    auto apply = [self, plan, completion, bloomOnly, persistOnSuccess](Renderer& renderer)
    {
        auto owner = self.lock();
        auto result = owner ? plan.apply(owner->_catalog) : failure("target_expired", "Settings facade no longer exists");
        if (!bloomOnly)
        {
            renderer.invalidateHistories(); // Includes reported partial application failures.
        }
        if (owner && (persistOnSuccess || owner->_automaticPersistence) && result.valid())
        {
            try
            {
                owner->persist();
            }
            catch (const std::exception& error)
            {
                result.issues.push_back({"persistence_failed", "", error.what()});
            }
        }
        if (completion)
        {
            completion(std::move(result));
        }
    };
    auto stale = [completion]
    {
        if (completion)
        {
            completion(failure("stale_renderer", "Renderer was replaced or rebound before the settings update"));
        }
    };
    if (bloomOnly)
    {
        delegate->enqueueCpuValueUpdate(_rendererGeneration, std::move(apply), std::move(stale));
    }
    else
    {
        delegate->enqueueRendererUpdate(_rendererGeneration, std::move(apply), std::move(stale));
    }
}

void RenderSettingsPreferences::queueQualityPreset(size_t index, Completion completion)
{
    if (index >= graphicsQualityPresets.size())
    {
        if (completion)
        {
            completion(failure("invalid_preset", "Unknown graphics quality preset"));
        }
        return;
    }
    std::vector<SettingChange> changes;
    try
    {
        changes = qualityPresetChanges(_catalog, graphicsQualityPresets[index], index == MediumQualityPresetIndex);
    }
    catch (const std::invalid_argument& error)
    {
        if (completion)
        {
            completion(failure("upscaling_unavailable", error.what()));
        }
        return;
    }
    if (changes.empty())
    {
        if (completion)
        {
            completion({});
        }
        return;
    }
    enqueue(SettingsCodec::prepare(_catalog, std::move(changes)), std::move(completion));
}

bool RenderSettingsPreferences::hasPersistence() const
{
    return _persistence != nullptr;
}

bool RenderSettingsPreferences::hasStoredSettings() const
{
    return _persistence && !_persistence->get(_key, std::string{}).empty();
}

void RenderSettingsPreferences::setAutomaticPersistence(bool enabled)
{
    if (enabled && !_persistence)
    {
        throw std::logic_error("Automatic settings persistence requires a preferences service");
    }
    _automaticPersistence = enabled;
}

void RenderSettingsPreferences::setExcludeSceneSettingsFromAutomaticPersistence(bool enabled)
{
    _excludeSceneSettingsFromPersistence = enabled;
}

void RenderSettingsPreferences::setUseDefaultQualityPreset(bool enabled)
{
    _useDefaultQualityPreset = enabled;
}

void RenderSettingsPreferences::queueRestore(UnknownSettingPolicy policy, Completion completion)
{
    if (!_persistence)
    {
        if (completion)
        {
            completion(failure("no_preferences", "No preferences service supplied"));
        }
        return;
    }
    try
    {
        const auto stored = _persistence->get(_key, std::string{});
        if (stored.empty())
        {
            if (completion)
            {
                completion({});
            }
            return;
        }
        auto document = SettingsCodec::parse(hexDecode(stored));
        if (_excludeSceneSettingsFromPersistence)
        {
            excludeSceneSettings(*document);
        }
        queueImport(*document, policy, completion);
    }
    catch (const std::exception& error)
    {
        if (completion)
        {
            completion(failure("invalid_document", error.what()));
        }
    }
}

void RenderSettingsPreferences::queueLoadDefaults(Completion completion)
{
    const auto defaults = _rendererDefaults.find(_catalog.rendererId());
    if (!_persistence || defaults == _rendererDefaults.end())
    {
        if (completion)
        {
            completion(failure("no_defaults", "Renderer defaults and preference storage must be available"));
        }
        return;
    }
    auto plan = SettingsCodec::validate(*defaults->second, _catalog, UnknownSettingPolicy::SkipUnknownOrUnavailable);
    if (_useDefaultQualityPreset && plan.result().valid())
    {
        auto changes = plan.changes();
        for (auto& setting : qualityPresetChanges(_catalog, defaultQualityPreset(), true))
        {
            const auto existing = std::find_if(changes.begin(), changes.end(), [&](const auto& change)
            {
                return change.handle.component == setting.handle.component && change.handle.property == setting.handle.property;
            });
            if (existing == changes.end())
            {
                changes.push_back(std::move(setting));
            }
            else
            {
                existing->value = std::move(setting.value);
            }
        }
        plan = SettingsCodec::prepare(_catalog, std::move(changes));
    }
    enqueue(std::move(plan), std::move(completion), true);
}

void RenderSettingsPreferences::persist() const
{
    if (!_persistence)
    {
        throw std::logic_error("No preferences service supplied");
    }
    // Preferences uses the legacy JsonNode writer; ASCII hex avoids its unescaped
    // string limitation without losing paths, Unicode or exact numeric strings.
    auto document = SettingsCodec::serialize(_catalog);
    if (_excludeSceneSettingsFromPersistence)
    {
        excludeSceneSettings(*document);
    }
    _persistence->set(_key, hexEncode(SettingsCodec::stringify(*document)));
    _persistence->save();
}

SettingsResult RenderSettingsPreferences::restore(const json::JsonNode* explicitDocument, UnknownSettingPolicy policy)
{
    try
    {
        if (explicitDocument)
        {
            auto plan = SettingsCodec::validate(*explicitDocument, _catalog, policy);
            if (_sceneEdits && std::any_of(plan.changes().begin(), plan.changes().end(), [](const auto& change)
                { return change.handle.component.starts_with("environment/") || change.handle.component.starts_with("light/"); }))
            {
                return failure("scene_edits_require_queue", "Apply authored scene settings through queued imports");
            }
            return plan.apply(_catalog);
        }
        if (!_persistence)
        {
            return failure("no_preferences", "No preferences service supplied");
        }
        const auto stored = _persistence->get(_key, std::string{});
        if (stored.empty())
        {
            return {};
        }
        auto document = SettingsCodec::parse(hexDecode(stored));
        if (_excludeSceneSettingsFromPersistence)
        {
            excludeSceneSettings(*document);
        }
        if (_sceneEdits)
        {
            excludeSceneSettings(*document);
        }
        return SettingsCodec::validate(*document, _catalog, policy).apply(_catalog);
    }
    catch (const std::exception& error)
    {
        return failure("invalid_document", error.what());
    }
}
}
