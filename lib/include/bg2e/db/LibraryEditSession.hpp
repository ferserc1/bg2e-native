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

#include <optional>
#include <span>

namespace bg2e::db {

struct LibraryNodeEdit {
    std::optional<std::string> id;
    std::optional<std::string> uuid;
    std::optional<std::string> name;
    std::optional<bool> hidden;
    std::optional<lib::ResourceReference> icon;
    // An engaged optional with a null pointer removes the metadata field.
    std::optional<std::shared_ptr<json::JsonNode>> metadata;
};

struct LibraryEditResult {
    std::vector<LibraryWarning> warnings;
    std::vector<lib::NodeHandle> added;
};

struct LibraryModelImport {
    std::filesystem::path file;
    // Scene exporters supply the drawable name, falling back to the node name.
    // Leaving the name empty uses the filename stem.
    std::string name;
};

struct LibraryImportCollision {
    std::filesystem::path source;
    std::filesystem::path destinationFolder;
};

class BG2E_API LibraryImportPlan {
  public:
    std::size_t importCount() const { return _imports.size(); }
    const std::vector<LibraryImportCollision>& collisions() const { return _collisions; }

  private:
    friend class LibraryEditSession;
    std::filesystem::path _libraryPath;
    std::vector<LibraryModelImport> _imports;
    std::vector<LibraryImportCollision> _collisions;
};

struct LibraryRemovalReview {
    std::vector<lib::NodeHandle> removable;
    std::vector<lib::NodeHandle> nonemptyGroups;
};

// Single-threaded editor for an existing catalog. Only this session may write
// the open library and its resource directory. The host serializes this
// session with resource review, recovery, and cleanup.
class BG2E_API LibraryEditSession {
  public:
    explicit LibraryEditSession(const std::filesystem::path& libraryPath);
    LibraryEditSession(const LibraryEditSession&) = delete;
    LibraryEditSession& operator=(const LibraryEditSession&) = delete;

    const std::filesystem::path& path() const { return _path; }
    const lib::Library& library() const { return _library; }
    const std::vector<LibraryWarning>& loadWarnings() const { return _loadWarnings; }
    // Handles obtained from an edit session are selection targets. Submit
    // mutations through the session so its published state stays in sync.
    lib::NodeHandle handle(const lib::Node& node);

    // An omitted parent addresses the root. Invalid parent handles are errors.
    LibraryEditResult createGroup(const std::optional<lib::NodeHandle>& parent, const LibraryNodeEdit& edit);
    LibraryEditResult createMaterial(const std::optional<lib::NodeHandle>& parent, const LibraryNodeEdit& edit,
        const utils::MaterialModifier& modifier);
    LibraryEditResult duplicateNode(const lib::NodeHandle& target);
    LibraryEditResult updateNode(const lib::NodeHandle& target, const LibraryNodeEdit& edit);
    // Publishes tightly packed, top-to-bottom RGBA8 pixels as a PNG and saves the icon.
    LibraryEditResult updateNodeIcon(const lib::NodeHandle& target,
        std::span<const uint8_t> pixels, uint32_t width, uint32_t height);
    LibraryEditResult updateMaterial(const lib::NodeHandle& target,
        const utils::MaterialModifier& modifier);

    LibraryImportPlan planImport(const std::vector<LibraryModelImport>& models) const;
    // Confirm only the eligible subset shown in the plan. A new collision or
    // failure aborts the transaction and removes its staged or published copies.
    LibraryEditResult importModels(const std::optional<lib::NodeHandle>& parent, const LibraryImportPlan& plan);
    LibraryEditResult recoverModel(const std::optional<lib::NodeHandle>& parent, const std::filesystem::path& relativeFile);

    LibraryRemovalReview reviewRemoval(const std::vector<lib::NodeHandle>& selection);
    // Accepts a confirmed selection of removable siblings. Resources stay on disk.
    LibraryEditResult removeNodes(const std::vector<lib::NodeHandle>& selection);

  private:
    lib::Node& requireNode(const lib::NodeHandle& target);
    lib::NodeList& children(const std::optional<lib::NodeHandle>& parent);
    LibraryEditResult append(lib::NodeList& list, std::vector<std::unique_ptr<lib::Node>> nodes);
    LibraryEditResult commitEdit(lib::Node& target, lib::Node& replacement);

    std::filesystem::path _path;
    lib::Library _library;
    std::vector<LibraryWarning> _loadWarnings;
};

}
