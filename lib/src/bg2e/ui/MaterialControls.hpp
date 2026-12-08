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

#include <bg2e/draw/MaterialBase.hpp>
#include <bg2e/math/glm.hpp>
#include <bg2e/ui/Value.hpp>
#include <imgui.h>

namespace bg2e::ui::detail {

inline bool materialUV(const char* label, int& value)
{
    return ImGui::Combo(label, &value, "Set 0\0Set 1\0");
}

inline bool materialChannel(const char* label, int& value)
{
    return ImGui::Combo(label, &value, "Red\0Green\0Blue\0Alpha\0");
}

inline bool materialScale(const char* label, glm::vec2& value)
{
    return ImGui::DragFloat2(label, &value.x, 0.01f);
}

inline bool materialScalar(const char* label, float& value)
{
    return ImGui::SliderFloat(label, &value, 0.0f, 1.0f);
}


inline bool materialBoolean(const char* label, bool& value)
{
    return ImGui::Checkbox(label, &value);
}

inline bool materialColor(const char* label, base::Color& value)
{
    return Value::colorPicker(label, value);
}

inline bool materialEmission(const char* label, float& value)
{
    return ImGui::DragFloat(label, &value, 0.05f, 0, 10000);
}

inline bool materialRefraction(const char* label, float& value)
{
    return ImGui::DragFloat(label, &value, 0.01f, 0, 4);
}

struct MaterialTextureControls {
    using Attributes = base::MaterialAttributes;

    draw::TextureSlot slot;
    const char* label;
    const char* sourceKey;
    const char* prefix;
    uint32_t (Attributes::*uv)() const;
    const glm::vec2& (Attributes::*scale)() const;
    uint32_t (Attributes::*channel)() const = nullptr;
    bool (Attributes::*invert)() const = nullptr;
    bool defaultLinear = false;
};

// One presentation order for scene materials and library patches. The
// indirect interpretation is a scene setting, outside the patch format.
template <typename Property, typename Texture, typename Indirect>
void drawMaterialControls(Property property, Texture texture, Indirect indirect)
{
    using Attributes = base::MaterialAttributes;
    using Slot = draw::TextureSlot;
    property("Albedo", "albedo", &Attributes::albedo, materialColor);
    texture(MaterialTextureControls{Slot::Albedo, "Albedo texture", "albedoTexture", "albedo",
        &Attributes::albedoUVSet, &Attributes::albedoScale});
    property("Metalness", "metalness", &Attributes::metalness, materialScalar);
    texture(MaterialTextureControls{Slot::Metalness, "Metalness texture", "metalnessTexture", "metalness",
        &Attributes::metalnessUVSet, &Attributes::metalnessScale, &Attributes::metalnessChannel,
        &Attributes::metalnessInvert, true});
    property("Roughness", "roughness", &Attributes::roughness, materialScalar);
    texture(MaterialTextureControls{Slot::Roughness, "Roughness texture", "roughnessTexture", "roughness",
        &Attributes::roughnessUVSet, &Attributes::roughnessScale, &Attributes::roughnessChannel,
        &Attributes::roughnessInvert, true});
    property("Alpha cutoff", "alphaCutoff", &Attributes::alphaCutoff, materialScalar);
    property("Sheen intensity", "sheenIntensity", &Attributes::sheenIntensity, materialScalar);
    property("Emission", "lightEmission", &Attributes::lightEmission, materialEmission);
    texture(MaterialTextureControls{Slot::LightEmission, "Emission texture", "lightEmissionTexture", "lightEmission",
        &Attributes::lightEmissionUVSet, &Attributes::lightEmissionScale, &Attributes::lightEmissionChannel,
        &Attributes::lightEmissionInvert});
    texture(MaterialTextureControls{Slot::Normal, "Normal texture", "normalTexture", "normal",
        &Attributes::normalUVSet, &Attributes::normalScale, nullptr, nullptr, true});
    indirect();
    texture(MaterialTextureControls{Slot::AmbientOcclusion, "AO texture", "ambientOcclussion", "ambientOcclussion",
        &Attributes::aoUVSet, &Attributes::aoScale, &Attributes::aoChannel});
    property("Refraction", "refractionFactor", &Attributes::refractionFactor, materialRefraction);
    property("Transparent", "isTransparent", &Attributes::isTransparent, materialBoolean);
    property("Solid", "isSolid", &Attributes::isSolid, materialBoolean);
    property("Unlit", "unlit", &Attributes::isUnlit, materialBoolean);
    property("Double sided", "doubleSided", &Attributes::doubleSided, materialBoolean);
    property("Fresnel", "fresnelTint", &Attributes::fresnelTint, materialColor);
    property("Sheen", "sheenColor", &Attributes::sheenColor, materialColor);
}

template <typename Content>
void drawMaterialTextureGroup(const char* label, Content content)
{
    if (ImGui::CollapsingHeader(label))
    {
        const auto& style = ImGui::GetStyle();
        const float padding = style.FramePadding.x * 2.0f;
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, style.FramePadding.y));
        ImGui::Indent(padding);
        content();
        ImGui::Unindent(padding);
        ImGui::Dummy(ImVec2(0.0f, style.FramePadding.y));
        ImGui::EndGroup();
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
            ImGui::GetColorU32(ImGuiCol_Border), style.FrameRounding);
        ImGui::Spacing();
    }
}

}
