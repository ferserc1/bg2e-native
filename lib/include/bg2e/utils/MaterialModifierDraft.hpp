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

#include <bg2e/utils/MaterialModifier.hpp>

#include <map>
#include <span>
#include <string_view>
#include <variant>

namespace bg2e::utils {

// Editable values and inclusion flags for a partial PBR material patch.
class BG2E_API MaterialModifierDraft {
  public:
    enum class FieldType
    {
        Number, Boolean, UVSet, Channel, Scale, Color, Texture
    };

    struct Field {
        std::string_view name;
        FieldType type;
    };

    using Value = std::variant<float, bool, uint32_t, glm::vec2, base::Color, std::string>;

    MaterialModifierDraft();
    explicit MaterialModifierDraft(const base::MaterialAttributes& material);
    explicit MaterialModifierDraft(const MaterialModifier& modifier);

    static std::span<const Field> fields();
    const Value* value(std::string_view name) const;
    bool includes(std::string_view name) const;
    const std::filesystem::path& basePath() const { return _basePath; }

    // Unknown fields and invalid values return false without changing the draft.
    // Assigning a value leaves inclusion unchanged. An empty texture path is
    // editable but produces no texture edit in the resulting modifier.
    bool setValue(std::string_view name, Value value);
    bool setIncluded(std::string_view name, bool included);
    MaterialModifier modifier() const;

  private:
    struct Entry {
        Value value;
        FieldType type;
        bool included;
    };

    std::map<std::string_view, Entry> _entries;
    std::filesystem::path _basePath;
};

}
