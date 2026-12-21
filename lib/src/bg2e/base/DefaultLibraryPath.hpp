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
#include <fstream>
#include <stdexcept>
#include <string>

namespace bg2e::base::detail {

inline std::filesystem::path standaloneLibraryPath(const std::filesystem::path& documents)
{
    return std::filesystem::absolute(documents / "bg2e Composer" / "libraries" / "default.json");
}

inline std::filesystem::path developmentLibraryPath(const std::filesystem::path& deployment)
{
    namespace fs = std::filesystem;
    const auto locator = deployment / "library-location.txt";
    std::ifstream input(locator);
    std::string line;
    if (fs::is_symlink(locator) || !std::getline(input, line) || line.empty() ||
        line.find('\0') != std::string::npos || input.peek() != std::char_traits<char>::eof())
    {
        throw std::runtime_error("Missing or invalid SDK catalog locator: " + locator.string() +
            ". Rebuild the development host to stage content/library/library.json.");
    }
    const fs::path relative(std::u8string(line.begin(), line.end()));
    if (relative.has_root_path() || relative.filename() != "library.json" ||
        relative.parent_path().filename() != "library" ||
        relative.parent_path().parent_path().filename() != "content")
    {
        throw std::runtime_error("Expected a relative path to content/library/library.json in " +
            locator.string() + ". Rebuild the development host.");
    }
    return (deployment / relative).lexically_normal();
}

}
