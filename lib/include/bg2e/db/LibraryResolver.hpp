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

#include <bg2e/db/library.hpp>
#include <bg2e/db/SceneResourceManager.hpp>

#include <optional>

namespace bg2e::db {

// One resolver per job. Node references belong to this resolver's private catalog.
class BG2E_API LibraryResolver {
  public:
    // Direct SDK lookup uses the current application snapshot.
    LibraryResolver();
    explicit LibraryResolver(std::shared_ptr<const LibrarySnapshot> source,
        std::filesystem::path document = {});

    // Only documents within known SDK roots inherit the host catalog.
    static LibraryResolver forDocument(const std::filesystem::path& document);
    static bool isReference(std::string_view value) noexcept;

    const std::filesystem::path& document() const { return _document; }
    const std::shared_ptr<const LibrarySnapshot>& snapshot() const { return _source; }

    // Bare slash-separated IDs. The first complete match determines type and availability.
    const lib::Node& node(std::string_view idPath) const &;
    const lib::Node& node(std::string_view) const && = delete;
    std::filesystem::path modelFile(std::string_view idPath) const;
    std::filesystem::path prefabFile(std::string_view idPath) const;
    utils::MaterialModifier materialModifier(std::string_view idPath) const;

    // Serialized model fields only. Other resource types keep their own path semantics.
    std::filesystem::path resolveModel(std::string_view value, const std::filesystem::path& base,
        std::string_view nodeName, std::string_view component) const;
    SceneFileReferences sceneReferences(std::shared_ptr<json::JsonNode> node,
        const std::filesystem::path& base) const;

  private:
    std::filesystem::path file(std::string_view idPath, std::string_view extension) const;

    std::shared_ptr<const LibrarySnapshot> _source;
    std::filesystem::path _document;
    mutable std::optional<LibraryLoadResult> _catalog;
};

}
