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

#include <bg2e/db/LibraryEditSession.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/scene/Scene.hpp>

namespace bg2e::draw {
class DrawableCache;
}

namespace bg2e::db {

class BG2E_API LibraryPrefab {
  public:
    static std::shared_ptr<json::JsonNode> readDocument(const std::filesystem::path& file);

    // The source resolver belongs to the input document, including foreign libraries.
    static LibraryEditResult importFile(LibraryEditSession& session, const std::optional<lib::NodeHandle>& parent,
        const std::filesystem::path& file, const LibraryResolver& source, const std::string& name);

    // Call at a stopped renderer update boundary with a realized selection.
    static LibraryEditResult importSubtree(LibraryEditSession& session, const std::optional<lib::NodeHandle>& parent,
        scene::Node& root, draw::Engine& engine, const std::string& name);

    // Without a cache this creates a detached CPU tree. A supplied cache realizes
    // resources before returning the tree. Parsed input is never modified.
    static std::shared_ptr<scene::Node> instantiate(const LibraryResolver& catalog, const std::string& idPath,
        std::shared_ptr<draw::DrawableCache> cache = {}, scene::SceneProgressCallback progress = {},
        std::shared_ptr<json::JsonNode> parsed = {});
};

}
