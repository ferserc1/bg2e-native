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

#include <string>
#include <filesystem>

#include <bg2e/common.hpp>

#ifdef __APPLE__

#define BG2E_IS_MAC 1

static const bool is_mac = true;
static const bool is_windows = false;
static const bool is_linux = false;

#elif defined(_WIN32)

#define BG2E_IS_WINDOWS 1

static const bool is_mac = false;
static const bool is_windows = true;
static const bool is_linux = false;

#else

#define BG2E_IS_LINUX 1

static const bool is_mac = false;
static const bool is_windows = false;
static const bool is_linux = true;

#endif

namespace bg2e {
namespace base {

enum class Platform
{
    macOS,
    Windows,
    Linux
};

class BG2E_API PlatformTools {
  public:
    static Platform currentPlatform();

    // Returns the absolute directory that anchors application resources. This
    // is the executable directory on Linux and Windows, and the application
    // bundle directory on macOS.
    static std::filesystem::path applicationPath();

    // Search application-relative locations for name/name.json. Return its
    // absolute directory, or an empty path if no regular file is found.
    static std::filesystem::path defaultScenePath(const std::string& sceneName);

    static std::filesystem::path shaderPath();
    static std::filesystem::path assetPath();
    static std::filesystem::path pluginPath();
    static std::filesystem::path settingsPath();
    static std::filesystem::path homePath();

    // Returns the user's configured Documents path, falling back to homePath()
    // if lookup fails. Does not create the directory or check write access.
    static std::filesystem::path documentsPath();

    // Absolute catalog path for the active host, or the standalone default. Does not create or open the catalog.
    static std::filesystem::path defaultLibraryPath();

    // Whether the platform supports desktop file manager integration.
    static bool isFileManagerAvailable() noexcept;

    // Requests selection of an existing file in the desktop file manager.
    // On Linux, may open the parent folder if selection is unavailable.
    static bool revealInFileManager(const std::filesystem::path& path) noexcept;
};

}
}
