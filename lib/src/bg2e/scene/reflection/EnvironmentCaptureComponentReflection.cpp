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

#include <bg2e/reflection/Registration.hpp>
#include <bg2e/scene/EnvironmentCaptureComponent.hpp>

#include <limits>

namespace {

using Capture = bg2e::scene::EnvironmentCaptureComponent;
using namespace bg2e::draw::pipeline;

template<class Settings, class Value>
auto field(bg2e::reflection::TypeInfoBuilder<Settings>& type, const char* key,
    const char* label, Value Settings::*member)
{
    auto property = type.template accessor<Value>(key,
        [member](const Settings& settings)
        {
            return settings.*member;
        },
        [member](Settings& settings, Value value)
        {
            settings.*member = value;
        });
    property.displayName(label);
    return property;
}

template<class Settings>
void lightingFields(bg2e::reflection::TypeInfoBuilder<Settings>& type)
{
    field(type, "enabled", "Enabled", &Settings::enabled).checkbox();
    field(type, "quality", "Quality", &Settings::quality).enumValue("Low", 0).enumValue("Medium", 1).enumValue("High", 2).enumValue("Ultra", 3);
    field(type, "sampleCount", "Samples", &Settings::sampleCount).range(1, 64);
    field(type, "useBlueNoise", "Use blue noise", &Settings::useBlueNoise).checkbox();
    field(type, "useShadows", "Trace shadows", &Settings::useShadows).checkbox();
    field(type, "shadowSamples", "Shadow samples", &Settings::shadowSamples).range(1, 64);
    field(type, "bias", "Ray bias", &Settings::bias).range(std::numeric_limits<float>::min(), std::numeric_limits<float>::max());
    field(type, "maxDistance", "Maximum ray distance", &Settings::maxDistance).range(std::numeric_limits<float>::min(), std::numeric_limits<float>::max());
}

bg2e::reflection::TypeRegistration<RTGISettings> globalIlluminationRegistration("CaptureRTGISettings",
    [](bg2e::reflection::TypeInfoBuilder<RTGISettings>& type)
    {
        lightingFields(type);
        field(type, "bounceCount", "Bounces", &RTGISettings::bounceCount).range(1, 8);
    });

bg2e::reflection::TypeRegistration<RTReflectionSettings> reflectionsRegistration("CaptureRTReflectionSettings",
    [](bg2e::reflection::TypeInfoBuilder<RTReflectionSettings>& type)
    {
        lightingFields(type);
        field(type, "maxRoughness", "Maximum roughness", &RTReflectionSettings::maxRoughness).range(0, 1);
        field(type, "roughnessSpread", "Roughness spread", &RTReflectionSettings::roughnessSpread).range(0, 16);
    });

bg2e::reflection::TypeRegistration<Capture> registration([](bg2e::reflection::TypeInfoBuilder<Capture>& type)
{
    type.displayName("Environment Capture");
    type.property("asset", &Capture::asset, &Capture::setAsset).displayName("Asset")
        .enumValue("Equirectangular", Capture::Asset::Panorama).enumValue("Cubemap faces", Capture::Asset::Faces);
    type.property("format", &Capture::format, &Capture::setFormat).displayName("Format")
        .enumValue("HDR", Capture::Format::HDR).enumValue("SDR", Capture::Format::SDR);
    type.property("directory", &Capture::directory, &Capture::setDirectory).displayName("Directory").directoryPicker();
    type.property("baseName", &Capture::baseName, &Capture::setBaseName).displayName("Base name");
    type.property("faceSize", &Capture::faceSize, &Capture::setFaceSize).displayName("Face resolution");
    type.property("nearPlane", &Capture::nearPlane, &Capture::setNearPlane).displayName("Near plane");
    type.property("farPlane", &Capture::farPlane, &Capture::setFarPlane).displayName("Far plane");
    type.object("globalIllumination", "CaptureRTGISettings", &Capture::globalIllumination, &Capture::editGlobalIllumination)
        .displayName("Ray-traced global illumination");
    type.object("reflections", "CaptureRTReflectionSettings", &Capture::reflections, &Capture::editReflections)
        .displayName("Ray-traced reflections");
    type.action("exportAssets", &Capture::exportAssets).displayName("Export Assets...");
});

}
