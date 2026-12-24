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

#include "PrefabCapture.hpp"
#include <bg2e/db/prefab.hpp>

namespace bg2e::db::detail {

// One transaction per save. Serialize calls and keep the report alive through
// destruction. Only prepareImages needs live image resources on the owning thread.
class PrefabPackage {
  public:
    PrefabPackage(SceneSaveReport& report, scene::SceneProgressCallback progress,
        std::function<bool()> cancelled = {});
    ~PrefabPackage();
    PrefabPackage(const PrefabPackage&) = delete;
    PrefabPackage& operator=(const PrefabPackage&) = delete;

    bool begin(const std::filesystem::path& selection);
    const std::filesystem::path& base() const
    {
        return _base;
    }

    // A native overwrite of the exact document covers only that file.
    // Ask separately if the dialog resolved elsewhere or more entries will go.
    bool needsFolderConfirmation() const
    {
        return _target.destination == PrefabDestination::ExistingPrefab &&
            (_target.pathChanged || _original.size() != 1 || !_original.contains(_target.path.filename()));
    }

    bool prepareImages(PrefabSnapshot& snapshot);
    PrefabSteps imageBatches(PrefabSnapshot& snapshot, scene::SceneProgressCallback notify);
    bool stage(PrefabSnapshot& snapshot, const scene::SceneProgressCallback& notify = {});
    bool validateCommit();
    bool publishChecked();
    bool commit();

  private:
    using Inventory = std::map<std::filesystem::path, std::pair<uintmax_t, std::filesystem::file_time_type>>;

    bool inventory(const std::filesystem::path& directory, Inventory& entries);
    bool checkpoint(const char* label, int completed);
    bool fail(std::string message);

    SceneSaveReport& _report;
    scene::SceneProgressCallback _progress;
    std::function<bool()> _cancelled;
    PrefabSaveTarget _target;
    Inventory _original;
    Inventory _staged;
    std::filesystem::path _base;
    std::filesystem::path _scratch;
    std::filesystem::path _stage;
    struct GeneratedImage {
        std::filesystem::path path;
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t channels = 4;
        bool hdr = false;
        std::vector<uint8_t> bytes;
    };

    std::map<std::string, GeneratedImage> _generated;
    bool _ready = false;
    bool _checked = false;
    std::filesystem::file_time_type _modified{};
    std::filesystem::file_time_type _stageModified{};
};

// Commit primitive for a checked destination and an exclusively owned workspace.
// A failed restore clears workspace so its owner leaves the backup intact.
bool publishPrefabDirectory(const std::filesystem::path& staged, const std::filesystem::path& destination,
    bool replacing, std::filesystem::path& workspace, std::string& error);

// The staged directory is private, newly created and may already contain
// packaged assets. Normal document IO must still reject unrelated directories.
bool writeStagedPrefab(const std::shared_ptr<json::JsonNode>& document,
    const std::filesystem::path& path, std::string& error);

}
