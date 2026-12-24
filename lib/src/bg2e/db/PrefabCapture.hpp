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

#include "PrefabGeometry.hpp"
#include "PrefabSteps.hpp"

#include <bg2e/db/scene.hpp>
#include <bg2e/draw/MaterialBase.hpp>

#include <filesystem>
#include <map>

namespace bg2e::db::detail {

// The map key is the pending package-relative string in material JSON.
// Consume procedural generators and live GPU fallback images on the owning thread.
struct PrefabImage {
    std::shared_ptr<base::Texture> source;
    std::shared_ptr<gpu::Image> pixels;
};

struct PrefabSnapshot {
    std::filesystem::path base;
    std::map<std::string, PrefabImage> images;
    std::shared_ptr<json::JsonNode> document;
    std::map<std::string, geo::Mesh> meshes;
};

// Run with scene edits and resource updates stopped. The base is the directory
// used for ordinary component references. No directory needs to exist.
[[nodiscard]] bool capturePrefab(scene::Node& root, draw::Engine& engine,
    const std::filesystem::path& base, PrefabSnapshot& output, SceneSaveReport& report);

PrefabSteps captureBatches(scene::Node& root, draw::Engine& engine, const std::filesystem::path& base,
    PrefabSnapshot& output, SceneSaveReport& report, scene::SceneProgressCallback progress);

// Worker-safe with exclusive access to the snapshot. Only uses copied CPU data.
// Publish the document only after this succeeds and image references are resolved.
[[nodiscard]] GeometryResult encodePrefabSnapshot(PrefabSnapshot& snapshot, std::string& error,
    const GeometryProgress& progress = {}, const scene::SceneProgressCallback& notify = {});

// Internal bridge to the ordinary scene writer and its procedural serializers.
using PrefabRecords = std::map<const scene::Component*, std::shared_ptr<json::JsonNode>>;
using CaptureMaterial = std::function<base::MaterialAttributes(const base::MaterialAttributes&,
    const std::shared_ptr<draw::MaterialBase>&, uint32_t firstSlot)>;

std::shared_ptr<json::JsonNode> prefabNode(scene::Node& root, const std::filesystem::path& base,
    PrefabRecords& records, const CaptureMaterial& capture, SceneSaveReport& report);

}
