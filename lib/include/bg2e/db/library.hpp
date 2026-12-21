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

#include <bg2e/lib/Library.hpp>

namespace bg2e::db {

struct LibraryWarning {
    std::string nodeUuid;
    std::string property;
    std::string message;
};

struct LibraryLoadResult {
    lib::Library library;
    std::vector<LibraryWarning> warnings;
};

struct LibrarySaveResult {
    std::vector<LibraryWarning> warnings;
};

// A committed SDK document. Each reader gets its own nodes, metadata and handles.
class BG2E_API LibrarySnapshot {
  public:
    static std::shared_ptr<const LibrarySnapshot> open(const std::filesystem::path& file);

    const std::filesystem::path& path() const { return _path; }
    LibraryLoadResult read() const;

  private:
    friend class LibraryEditSession;
    explicit LibrarySnapshot(std::filesystem::path file);

    std::filesystem::path _path;
    LibraryLoadResult _catalog;
};

// Throws on unreadable or malformed documents. Recoverable issues are logged
// and returned as warnings. Loading does not instantiate assets.
BG2E_API LibraryLoadResult loadLibrary(const std::filesystem::path& file);

// Packages resources before publishing the JSON. Throws on IO failure.
// The caller serializes writers to the same destination.
BG2E_API LibrarySaveResult saveLibrary(const lib::Library& library,
    const std::filesystem::path& file);

}
