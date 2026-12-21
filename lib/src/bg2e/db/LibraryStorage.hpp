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

#include <algorithm>
#include <set>

namespace bg2e::db::detail {

inline std::filesystem::path resourceDirectory(const std::filesystem::path& file)
{
    return file.parent_path() / file.stem();
}

inline bool validRelativeFile(const std::filesystem::path& path)
{
    return !path.empty() && !path.has_root_path() &&
        path.native().find(std::filesystem::path::value_type{}) == std::filesystem::path::string_type::npos &&
        std::find(path.begin(), path.end(), "..") == path.end();
}

std::set<std::filesystem::path> modelFiles(const std::filesystem::path& model);
std::filesystem::path copyModelPackage(const std::filesystem::path& source,
    const std::set<std::filesystem::path>& files, const std::filesystem::path& target);

bool componentWithoutFiles(const std::string& type);
std::vector<LibraryWarning> changedBindings(const LibrarySnapshot& previous, const lib::Library& edited);

LibrarySaveResult saveEditedLibrary(lib::Library& library, const std::filesystem::path& file,
    LibraryLoadResult* committed, std::vector<LibraryWarning> warnings = {});

}
