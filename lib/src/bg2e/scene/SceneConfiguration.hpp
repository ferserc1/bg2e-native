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

#include <bg2e/base/PlatformTools.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace bg2e::scene::detail {

inline std::filesystem::path sceneDirectory(const std::filesystem::path& config, const std::string& search)
{
    const std::filesystem::path relative(std::u8string(search.begin(), search.end()));
    if (relative.has_root_path() || search.find_first_of("\\:") != std::string::npos ||
        search.find('\0') != std::string::npos)
    {
        return {};
    }
    return search.empty() ? config.parent_path() : (config.parent_path() / relative).lexically_normal();
}

inline std::filesystem::path runtimeSceneConfig()
{
    namespace fs = std::filesystem;
    const auto app = base::PlatformTools::applicationPath();
#ifdef BG2E_IS_MAC
    // applicationPath() returns the .app, not its executable directory.
    const std::vector<fs::path> locations{
        app / "Contents/MacOS", app, app / "Contents", app.parent_path()
    };
#else
    const std::vector<fs::path> locations{app, app.parent_path()};
#endif
    for (const auto& directory : locations)
    {
        const auto config = directory / "scene-config.json";
        if (fs::exists(config))
        {
            return config;
        }
    }
    return {};
}

}
