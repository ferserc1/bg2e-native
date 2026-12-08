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

#include <bg2e/utils/MaterialModifierDraft.hpp>
#include <bg2e/json/NodeReader.hpp>
#include "../json/StrictJsonParser.hpp"
#include "../base/TextDiagnostics.hpp"

#include <cmath>
#include <array>
#include <optional>
#include <utility>

namespace bg2e::utils {
namespace {

using FieldType = MaterialModifierDraft::FieldType;

// Patch names, types and MaterialAttributes accessors. Indirect fields are
// captured only when the AO slot carries ordinary ambient occlusion.
#define BG2E_MATERIAL_PATCH_FIELDS(X) \
    X(alphaCutoff, Number, float, alphaCutoff, setAlphaCutoff, Ordinary) \
    X(refractionFactor, Number, float, refractionFactor, setRefractionFactor, Ordinary) \
    X(metalness, Number, float, metalness, setMetalness, Ordinary) \
    X(roughness, Number, float, roughness, setRoughness, Ordinary) \
    X(sheenIntensity, Number, float, sheenIntensity, setSheenIntensity, Ordinary) \
    X(lightEmission, Number, float, lightEmission, setLightEmission, Ordinary) \
    X(isTransparent, Boolean, bool, isTransparent, setIsTransparent, Ordinary) \
    X(isSolid, Boolean, bool, isSolid, setIsSolid, Ordinary) \
    X(doubleSided, Boolean, bool, doubleSided, setDoubleSided, Ordinary) \
    X(unlit, Boolean, bool, isUnlit, setIsUnlit, Ordinary) \
    X(metalnessInvert, Boolean, bool, metalnessInvert, setMetalnessInvert, Ordinary) \
    X(roughnessInvert, Boolean, bool, roughnessInvert, setRoughnessInvert, Ordinary) \
    X(lightEmissionInvert, Boolean, bool, lightEmissionInvert, setLightEmissionInvert, Ordinary) \
    X(albedoUV, UVSet, uint32_t, albedoUVSet, setAlbedoUVSet, Ordinary) \
    X(metalnessChannel, Channel, uint32_t, metalnessChannel, setMetalnessChannel, Ordinary) \
    X(metalnessUV, UVSet, uint32_t, metalnessUVSet, setMetalnessUVSet, Ordinary) \
    X(roughnessChannel, Channel, uint32_t, roughnessChannel, setRoughnessChannel, Ordinary) \
    X(roughnessUV, UVSet, uint32_t, roughnessUVSet, setRoughnessUVSet, Ordinary) \
    X(normalUV, UVSet, uint32_t, normalUVSet, setNormalUVSet, Ordinary) \
    X(ambientOcclussionChannel, Channel, uint32_t, aoChannel, setAoChannel, Indirect) \
    X(ambientOcclussionUV, UVSet, uint32_t, aoUVSet, setAoUVSet, Indirect) \
    X(lightEmissionChannel, Channel, uint32_t, lightEmissionChannel, setLightEmissionChannel, Ordinary) \
    X(lightEmissionUV, UVSet, uint32_t, lightEmissionUVSet, setLightEmissionUVSet, Ordinary) \
    X(albedoScale, Scale, glm::vec2, albedoScale, setAlbedoScale, Ordinary) \
    X(normalScale, Scale, glm::vec2, normalScale, setNormalScale, Ordinary) \
    X(metalnessScale, Scale, glm::vec2, metalnessScale, setMetalnessScale, Ordinary) \
    X(roughnessScale, Scale, glm::vec2, roughnessScale, setRoughnessScale, Ordinary) \
    X(ambientOcclussionScale, Scale, glm::vec2, aoScale, setAoScale, Indirect) \
    X(lightEmissionScale, Scale, glm::vec2, lightEmissionScale, setLightEmissionScale, Ordinary) \
    X(albedo, Color, base::Color, albedo, setAlbedo, Ordinary) \
    X(fresnelTint, Color, base::Color, fresnelTint, setFresnelTint, Ordinary) \
    X(sheenColor, Color, base::Color, sheenColor, setSheenColor, Ordinary) \
    X(albedoTexture, Texture, std::string, albedoTexture, setAlbedoTexture, Ordinary) \
    X(normalTexture, Texture, std::string, normalTexture, setNormalTexture, Ordinary) \
    X(metalnessTexture, Texture, std::string, metalnessTexture, setMetalnessTexture, Ordinary) \
    X(roughnessTexture, Texture, std::string, roughnessTexture, setRoughnessTexture, Ordinary) \
    X(ambientOcclussion, Texture, std::string, aoTexture, setAoTexture, Indirect) \
    X(lightEmissionTexture, Texture, std::string, lightEmissionTexture, setLightEmissionTexture, Ordinary)


template <typename T>
bool validValue(const T& value, FieldType type)
{
    if constexpr (std::is_same_v<T, float>)
    {
        return std::isfinite(value);
    }
    else if constexpr (std::is_same_v<T, uint32_t>)
    {
        return value <= (type == FieldType::UVSet ? 1u : 3u);
    }
    else if constexpr (std::is_same_v<T, glm::vec2>)
    {
        return std::isfinite(value.x) && std::isfinite(value.y);
    }
    else
    {
        return true;
    }
}

template <typename T>
std::optional<T> readField(const json::ObjectReader& reader, const char* key, FieldType type)
{
    if constexpr (std::is_same_v<T, float>)
    {
        auto value = reader.getNumber(key);
        return value && validValue(*value, type) ? value : std::nullopt;
    }
    else if constexpr (std::is_same_v<T, bool>)
    {
        return reader.getBool(key);
    }
    else if constexpr (std::is_same_v<T, uint32_t>)
    {
        auto value = reader.getInteger<uint32_t>(key);
        return value && validValue(*value, type) ? value : std::nullopt;
    }
    else if constexpr (std::is_same_v<T, glm::vec2>)
    {
        auto value = reader.getGlmVec2(key);
        return value && validValue(*value, type) ? value : std::nullopt;
    }
    else if constexpr (std::is_same_v<T, base::Color>)
    {
        if (auto value = reader.getColor(key))
        {
            return value;
        }
        if (auto value = reader.getVec3(key))
        {
            return base::Color((*value)[0], (*value)[1], (*value)[2], 1.0f);
        }
        return std::nullopt;
    }
    else if constexpr (std::is_same_v<T, std::string>)
    {
        auto value = reader.getString(key);
        return value && !value->empty() ? value : std::nullopt;
    }
}

std::shared_ptr<base::Texture> texture(const std::filesystem::path& basePath,
                                       const std::string& filename)
{
    auto result = std::make_shared<base::Texture>();
    result->setImageFilePath((basePath / filename).lexically_normal().string());
    result->setMagFilter(base::Texture::FilterLinear);
    result->setMinFilter(base::Texture::FilterLinear);
    result->setUseMipmaps(true);
    return result;
}

template <typename T, typename Setter>
void applyField(const std::optional<T>& value, const std::filesystem::path& basePath, Setter setter)
{
    if (value)
    {
        if constexpr (std::is_same_v<T, std::string>)
        {
            setter(texture(basePath, *value));
        }
        else
        {
            setter(*value);
        }
    }
}

template <typename T>
T captureValue(const T& value)
{
    return value;
}

std::string captureValue(const std::shared_ptr<base::Texture>& value)
{
    return value && value->type() == base::Texture::TypeFilesystem ? value->imageFilePath() : std::string{};
}

} // namespace

struct MaterialModifier::Data {
    std::filesystem::path basePath;
#define BG2E_DECLARE_FIELD(name, kind, type, getter, setter, mode) std::optional<type> name;
    BG2E_MATERIAL_PATCH_FIELDS(BG2E_DECLARE_FIELD)
#undef BG2E_DECLARE_FIELD
};

MaterialModifier::MaterialModifier(const std::string& text, const std::filesystem::path& path)
{
    try
    {
        auto node = json::detail::StrictJsonParser(text).parse();
        _data = MaterialModifier(node, path)._data;
    }
    catch (const std::logic_error&)
    {
    }
}

MaterialModifier::MaterialModifier(const std::shared_ptr<json::JsonNode>& node,
                                   const std::filesystem::path& path)
{
    json::ObjectReader reader(node);
    if (!reader.isValid())
    {
        return;
    }
    if (!reader.isUndefined("class") && reader.getString("class").value_or("") != "PBRMaterial")
    {
        return;
    }

    auto data = std::make_shared<Data>();
    data->basePath = path;
#define BG2E_READ_FIELD(name, kind, type, getter, setter, mode) \
    data->name = readField<type>(reader, #name, FieldType::kind);
    BG2E_MATERIAL_PATCH_FIELDS(BG2E_READ_FIELD)
#undef BG2E_READ_FIELD
    _data = std::move(data);
}

std::shared_ptr<json::JsonNode> MaterialModifier::libraryProperties() const
{
    if (!_data)
    {
        return nullptr;
    }
    json::JsonObject properties;
    const auto write = [&properties](const char* key, const auto& value)
    {
        if (value)
        {
            properties.emplace(key, json::JSON(*value));
        }
    };
#define BG2E_WRITE_FIELD(name, kind, type, getter, setter, mode) write(#name, _data->name);
    BG2E_MATERIAL_PATCH_FIELDS(BG2E_WRITE_FIELD)
#undef BG2E_WRITE_FIELD
    return json::JSON(std::move(properties));
}

const std::filesystem::path& MaterialModifier::libraryBasePath() const
{
    return _data->basePath;
}

MaterialModifierDraft::MaterialModifierDraft() : MaterialModifierDraft(base::MaterialAttributes{})
{
}

MaterialModifierDraft::MaterialModifierDraft(const base::MaterialAttributes& material)
{
    const base::MaterialAttributes defaults;
    constexpr bool Ordinary = true;
    const bool Indirect =
        material.indirectTextureMode() == base::MaterialAttributes::IndirectTextureMode::AmbientOcclusion;
    const auto capture = [this](std::string_view name, FieldType type, bool included, auto current, auto fallback)
    {
        const bool valid = validValue(current, type);
        _entries.emplace(name, Entry{included && valid ? std::move(current) : std::move(fallback),
            type, included && valid});
    };
#define BG2E_CAPTURE_FIELD(name, kind, type, getter, setter, mode) \
    capture(#name, FieldType::kind, mode, captureValue(material.getter()), captureValue(defaults.getter()));
    BG2E_MATERIAL_PATCH_FIELDS(BG2E_CAPTURE_FIELD)
#undef BG2E_CAPTURE_FIELD
}

MaterialModifierDraft::MaterialModifierDraft(const MaterialModifier& modifier) : MaterialModifierDraft()
{
    for (auto& field : _entries)
    {
        field.second.included = false;
    }
    if (modifier._data)
    {
        _basePath = modifier._data->basePath;
#define BG2E_LOAD_FIELD(name, kind, type, getter, setter, mode) \
        if (const auto& value = modifier._data->name) \
        { \
            _entries.at(#name) = Entry{*value, FieldType::kind, true}; \
        }
        BG2E_MATERIAL_PATCH_FIELDS(BG2E_LOAD_FIELD)
#undef BG2E_LOAD_FIELD
    }
}

std::span<const MaterialModifierDraft::Field> MaterialModifierDraft::fields()
{
    static constexpr Field descriptors[] = {
#define BG2E_DESCRIBE_FIELD(name, kind, type, getter, setter, mode) {#name, FieldType::kind},
        BG2E_MATERIAL_PATCH_FIELDS(BG2E_DESCRIBE_FIELD)
#undef BG2E_DESCRIBE_FIELD
    };
    return descriptors;
}

const MaterialModifierDraft::Value* MaterialModifierDraft::value(std::string_view name) const
{
    const auto entry = _entries.find(name);
    return entry == _entries.end() ? nullptr : &entry->second.value;
}

bool MaterialModifierDraft::includes(std::string_view name) const
{
    const auto entry = _entries.find(name);
    return entry != _entries.end() && entry->second.included;
}

bool MaterialModifierDraft::setValue(std::string_view name, Value value)
{
    const auto entry = _entries.find(name);
    if (entry == _entries.end() || entry->second.value.index() != value.index())
    {
        return false;
    }
    const auto validate = [type = entry->second.type](const auto& candidate)
    {
        return validValue(candidate, type);
    };
    if (!std::visit(validate, value))
    {
        return false;
    }
    entry->second.value = std::move(value);
    return true;
}

bool MaterialModifierDraft::setIncluded(std::string_view name, bool included)
{
    const auto entry = _entries.find(name);
    if (entry == _entries.end())
    {
        return false;
    }
    entry->second.included = included;
    return true;
}

MaterialModifier MaterialModifierDraft::modifier() const
{
    const auto writeValue = [](const auto& value)
    {
        return json::JSON(value);
    };
    json::JsonObject patch;
    for (const auto& [name, entry] : _entries)
    {
        if (entry.included)
        {
            patch.emplace(name, std::visit(writeValue, entry.value));
        }
    }
    return MaterialModifier(json::JSON(std::move(patch)), _basePath);
}

bool MaterialModifier::isValid() const
{
    return static_cast<bool>(_data);
}

bool MaterialModifier::apply(base::MaterialAttributes& material) const
{
    if (!_data)
    {
        return false;
    }
    const auto& data = *_data;
#define BG2E_APPLY_FIELD(name, kind, type, getter, setter, mode) \
    applyField(data.name, data.basePath, [&material](auto&& value) \
    { \
        material.setter(std::forward<decltype(value)>(value)); \
    });
    BG2E_MATERIAL_PATCH_FIELDS(BG2E_APPLY_FIELD)
#undef BG2E_APPLY_FIELD
#undef BG2E_MATERIAL_PATCH_FIELDS
    return true;
}

bool MaterialModifier::changesTextureSource(uint32_t slot) const noexcept
{
    if (!_data)
    {
        return false;
    }
    const std::array<bool, 6> edits{bool(_data->albedoTexture), bool(_data->metalnessTexture),
        bool(_data->roughnessTexture), bool(_data->normalTexture), bool(_data->ambientOcclussion),
        bool(_data->lightEmissionTexture)};
    if (slot >= edits.size())
    {
        base::detail::textWarning("Unknown texture slot in material patch inspection; edit ignored.");
        return false;
    }
    return edits[slot];
}


bool MaterialModifier::apply(draw::MaterialBase& material, TextureLoadedCallback callback) const
{
    if (!apply(material.materialAttributes()))
    {
        return false;
    }
    material.updateTextures(std::move(callback));
    return true;
}

bool MaterialModifier::apply(const std::shared_ptr<draw::MaterialBase>& material,
                             TextureLoadedCallback callback) const
{
    return material && apply(*material, std::move(callback));
}

bool MaterialModifier::apply(draw::Drawable& drawable, uint32_t index,
                             TextureLoadedCallback callback) const
{
    if (!_data || index >= drawable.submeshesCount())
    {
        return false;
    }
    // Resolve the runtime target before touching CPU data.
    auto live = drawable.isLoaded() ? drawable.drawMaterial(index) : nullptr;
    if (drawable.isLoaded() && !live)
    {
        return false;
    }
    apply(drawable.materialDefinition(index));
    if (live)
    {
        apply(live, std::move(callback));
    }
    return true;
}

bool MaterialModifier::apply(draw::Drawable& drawable, const std::string& submeshName,
                             TextureLoadedCallback callback) const
{
    for (uint32_t i = 0; i < drawable.submeshesCount(); ++i)
    {
        if (drawable.submeshName(i) == submeshName)
        {
            return apply(drawable, i, std::move(callback));
        }
    }
    return false;
}

std::size_t MaterialModifier::applyAll(draw::Drawable& drawable,
                                       TextureLoadedCallback callback) const
{
    std::size_t count = 0;
    for (uint32_t i = 0; i < drawable.submeshesCount(); ++i)
    {
        if (apply(drawable, i, callback))
        {
            ++count;
        }
    }
    return count;
}

std::size_t MaterialModifier::applyAll(draw::Drawable& drawable, const std::string& group,
                                       TextureLoadedCallback callback) const
{
    std::size_t count = 0;
    for (uint32_t i = 0; i < drawable.submeshesCount(); ++i)
    {
        if (drawable.submeshGroupName(i) == group && apply(drawable, i, callback))
        {
            ++count;
        }
    }
    return count;
}

std::size_t MaterialModifier::applyAll(draw::Drawable& drawable, const std::regex& pattern,
                                       TextureLoadedCallback callback) const
{
    std::size_t count = 0;
    for (uint32_t i = 0; i < drawable.submeshesCount(); ++i)
    {
        if (std::regex_search(drawable.submeshGroupName(i), pattern) &&
            apply(drawable, i, callback))
        {
            ++count;
        }
    }
    return count;
}

}
