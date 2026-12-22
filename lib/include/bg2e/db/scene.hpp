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

#include <bg2e/scene/Scene.hpp>

#include <memory>
#include <string>
#include <vector>
#include <filesystem>

namespace bg2e {

namespace db {

// A successful partial save has warnings and must not clear the editor's dirty
// state. A failed save has an error and leaves the destination unchanged.
struct SceneSaveReport {
    std::vector<std::string> warnings;
    std::string error;
};

// Representation IO preserves unknown fields/components without constructing a
// graph or opening referenced assets. Neither operation exports GPU resources.
extern BG2E_API std::shared_ptr<json::JsonNode> readSceneDocument(const std::filesystem::path& filePath);
// Check a parsed document, registered component types, enabled camera projection
// and direct file references without constructing a scene or reading asset contents.
[[nodiscard]] BG2E_API bool validateSceneForPlayback(const std::shared_ptr<json::JsonNode>& document,
    const std::filesystem::path& file, std::string& error);

extern BG2E_API void writeSceneDocument(std::shared_ptr<json::JsonNode> document,
    const std::filesystem::path& filePath);
// Atomic representation-only save; rewrites relative paths but copies no assets.
// Text stays editable and its generated albedo is omitted. Unserializable
// components are skipped with warnings. False leaves the destination unchanged.
extern BG2E_API bool saveSceneReferences(scene::Node* root, const std::filesystem::path& filePath,
    scene::SceneProgressCallback onProgress = nullptr) noexcept;
extern BG2E_API bool saveSceneReferences(scene::Node* root, const std::filesystem::path& filePath,
    scene::SceneProgressCallback onProgress, SceneSaveReport& report) noexcept;

// Builds a graph of CPU attributes and unresolved source references only.
extern BG2E_API std::shared_ptr<scene::Scene> loadScene(const std::filesystem::path& filePath,
    scene::SceneProgressCallback onProgress = nullptr);
extern BG2E_API std::shared_ptr<scene::Scene> loadScene(const std::filesystem::path& basePath,
    const std::string& fileName, scene::SceneProgressCallback onProgress = nullptr);
// Realizes mesh/material resources using only the supplied draw context.
extern BG2E_API std::shared_ptr<scene::Scene> loadScene(const std::filesystem::path& filePath,
    draw::Engine& engine, scene::SceneProgressCallback onProgress = nullptr);
extern BG2E_API std::shared_ptr<scene::Scene> loadScene(const std::filesystem::path& basePath,
    const std::string& fileName, draw::Engine& engine, scene::SceneProgressCallback onProgress = nullptr);

// Complete resource snapshot. Call at a stopped submission boundary. Each used
// drawable identity is exported once; ownerless resources use original defaults.
// Intended model files are replaced with rollback backups; collision copies use
// unused names. Dependencies precede the atomic main-document replacement.
// Text is embedded, never baked to BG2. Fonts, supplied/adjacent license notices
// and other material images are copied; authored live references are restored.
// Resource/component failures are isolated: saves a recoverable graph only when
// its model/image references have complete staged or existing targets. Otherwise
// leaves the prior document/files intact. Warnings distinguish partial saves;
// false means no document was published. Never propagates exceptions.
extern BG2E_API bool saveScene(scene::Node* root, draw::Engine& engine,
    const std::filesystem::path& path, scene::SceneProgressCallback progress = nullptr) noexcept;
extern BG2E_API bool saveScene(scene::Node* root, draw::Engine& engine,
    const std::filesystem::path& path, scene::SceneProgressCallback progress, SceneSaveReport& report) noexcept;


}
}
