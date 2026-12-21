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

#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>

namespace bg2e::lib::detail {

inline bool insideDirectory(const std::filesystem::path& directory,
    const std::filesystem::path& path)
{
    const auto relative = path.lexically_relative(directory);
    return !relative.empty() && !relative.has_root_path() && *relative.begin() != "..";
}

inline void validateId(std::string_view path)
{
    if (path.find('\0') != path.npos || path.find('\\') != path.npos || path.starts_with("@library/"))
    {
        throw std::invalid_argument("Invalid library ID path: " + std::string(path));
    }
    auto rest = path;
    while (true)
    {
        const auto slash = rest.find('/');
        const auto segment = rest.substr(0, slash);
        if (segment.empty() || segment == "." || segment == "..")
        {
            throw std::invalid_argument("Invalid library ID path: " + std::string(path));
        }
        if (slash == rest.npos)
        {
            return;
        }
        rest.remove_prefix(slash + 1);
    }
}

}
