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

#include <bg2e/common.hpp>
#include <bg2e/json/JsonNode.hpp>
#include <bg2e/db/scene.hpp>

#include <filesystem>
#include <memory>
#include <string>

namespace bg2e::db {

enum class PrefabDestination
{
    Invalid,
    NewDirectory,
    EmptyDirectory,
    ExistingPrefab,
    UnrelatedContent
};

struct PrefabSaveTarget {
    std::filesystem::path path;
    PrefabDestination destination = PrefabDestination::Invalid;
    bool pathChanged = false;
};

// Failures return an empty path, null document or false and set error.
// Resolution never creates files. Inspection also checks the existing envelope.
// Only NewDirectory, EmptyDirectory and ExistingPrefab are eligible for saving.
// Confirm replacement of an existing package at target.path.parent_path().
[[nodiscard]] BG2E_API std::filesystem::path resolvePrefabLoadPath(
    const std::filesystem::path& selection, std::string& error);
[[nodiscard]] BG2E_API std::filesystem::path resolvePrefabSavePath(
    const std::filesystem::path& selection, std::string& error);
[[nodiscard]] BG2E_API PrefabSaveTarget inspectPrefabSaveTarget(
    const std::filesystem::path& selection, std::string& error);

// Representation only. No component factories, geometry decoding or asset IO.
// Read a package directory or its matching file. Write only the JSON file at
// the resolved save destination, preserving all other files. Callbacks run
// synchronously on the calling thread.
[[nodiscard]] BG2E_API std::shared_ptr<json::JsonNode> readPrefabDocument(
    const std::filesystem::path& selection, std::string& error,
    scene::SceneProgressCallback progress = nullptr);
[[nodiscard]] BG2E_API bool writePrefabDocument(
    const std::shared_ptr<json::JsonNode>& document, const std::filesystem::path& selection,
    std::string& error, scene::SceneProgressCallback progress = nullptr);

// loadPrefab and savePrefab invoke progress synchronously on the caller.
// The label describes the current work. Processed ticks never decrease and
// reach 10000 of 10000 only on a successful load or committed package.
// Load one detached subtree on the calling thread, without an engine or
// playback requirements. Retain the root until deferred resource binding.
// Returns null and logs a diagnostic on failure.
[[nodiscard]] BG2E_API std::shared_ptr<scene::Node> loadPrefab(
    const std::filesystem::path& selection, scene::SceneProgressCallback progress = nullptr) noexcept;

// Realize at a stopped resource-update boundary. An omitted cache creates a
// private context. Supply the destination document cache to insert there.
[[nodiscard]] BG2E_API std::shared_ptr<scene::Node> loadPrefab(
    const std::filesystem::path& selection, draw::Engine& engine,
    scene::SceneProgressCallback progress = nullptr, std::shared_ptr<draw::DrawableCache> cache = {}) noexcept;

// Complete package replacement. Confirm the resolved directory in the caller.
// Invoke at a stopped resource-update boundary. A failed operation does not
// publish a new package. Check report.error for a retained recovery path.
[[nodiscard]] BG2E_API bool savePrefab(scene::Node* root, draw::Engine& engine,
    const std::filesystem::path& selection, scene::SceneProgressCallback progress = nullptr) noexcept;
[[nodiscard]] BG2E_API bool savePrefab(scene::Node* root, draw::Engine& engine,
    const std::filesystem::path& selection, scene::SceneProgressCallback progress, SceneSaveReport& report) noexcept;

}
