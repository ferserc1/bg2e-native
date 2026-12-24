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

#include "LibraryStorage.hpp"
#include <bg2e/db/LibraryResolver.hpp>

#include <cctype>

namespace bg2e::db::detail {

inline bool portablePrefabPath(const std::filesystem::path& path)
{
    const auto text = path.generic_string();
    return validRelativeFile(path) && path == path.lexically_normal() && path.has_filename() &&
        text.find_first_of("\\:") == std::string::npos && !LibraryResolver::isReference(text);
}

inline bool prefabModelFile(const std::filesystem::path& path)
{
    auto ext = path.extension().string();
    for (auto& ch : ext)
    {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return ext == ".bg2" || ext == ".vwglb" || ext == ".bg2prefab" ||
        ext == ".obj" || ext == ".glb" || ext == ".gltf";
}

}
