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

#include <filesystem>
#include <string>
#include <vector>

namespace bg2e::db {

struct LibraryResourceFile {
    std::filesystem::path path;
    uintmax_t bytes = 0;
    std::filesystem::file_time_type modified{};
};

struct LibraryResourceAnalysis {
    std::filesystem::path libraryPath;
    // Entry paths are relative to the library's resource directory.
    std::vector<std::filesystem::path> resources;
    std::vector<std::filesystem::path> missingResources;
    std::vector<LibraryResourceFile> unusedFiles;
    std::vector<std::string> warnings;
    std::vector<std::string> entriesWithoutKnownCallers;
    bool sharedCatalog = false;
    bool cleanupBlocked = false;
};

class BG2E_API LibraryCleanupPlan {
  public:
    const LibraryResourceAnalysis& analysis() const { return _analysis; }
    const std::vector<std::filesystem::path>& selectedFiles() const { return _selectedFiles; }

  private:
    friend class LibraryResourceManager;
    LibraryResourceAnalysis _analysis;
    std::vector<std::filesystem::path> _selectedFiles;
};

struct LibraryCleanupResult {
    std::vector<std::filesystem::path> deleted;
    std::vector<std::string> errors;
};

// The host blocks catalog edits while reviewing resources and refreshes the
// analysis after recovery or cleanup. External writers are unsupported.
class BG2E_API LibraryResourceManager {
  public:
    static LibraryResourceAnalysis analyze(const std::filesystem::path& libraryPath);
    // Explicit SDK review also works without a running host.
    static LibraryResourceAnalysis analyzeShared(const std::filesystem::path& libraryPath);
    // Check staged catalog resources and logical references in every packaged scene.
    // Run after application component registration. Never writes to the package.
    static void verifyPackage(const std::filesystem::path& libraryPath, const std::filesystem::path& sceneRoot);

    // Only reviewed unused files can be selected. A blocked analysis cannot
    // authorize cleanup, even if a caller acknowledges the warnings.
    static LibraryCleanupPlan createCleanupPlan(const LibraryResourceAnalysis& analysis,
        const std::vector<std::filesystem::path>& selectedFiles);
    // Rechecks the selected paths. Individual failures leave other deletions
    // intact and are returned with the corresponding relative path.
    static LibraryCleanupResult executeCleanup(const LibraryCleanupPlan& plan);
};

}
