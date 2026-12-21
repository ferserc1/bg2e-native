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

#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/app/MainLoop.hpp>

#include "DefaultLibraryPath.hpp"

#include <string>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <vector>

#ifdef BG2E_IS_LINUX
#include <glib.h>
#if !defined(__ANDROID__)
#include <gio/gio.h>
#endif
#include <pwd.h>
#include <unistd.h>
#endif

#ifdef BG2E_IS_WINDOWS

#include <Windows.h>
#include <ShlObj_core.h>
#include <KnownFolders.h>
#include <objbase.h>
#include <winapifamily.h>

#if WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Ole32.lib")
#endif

#endif

bg2e::base::Platform bg2e::base::PlatformTools::currentPlatform()
{
#ifdef BG2E_IS_MAC
    return Platform::macOS;
#elif defined BG2E_IS_WINDOWS
    return Platform::Windows;
#else
    return Platform::Linux;
#endif
}

#ifndef BG2E_IS_MAC

std::filesystem::path bg2e::base::PlatformTools::applicationPath()
{
    namespace fs = std::filesystem;

#ifdef BG2E_IS_LINUX
    std::error_code error;
    auto executable = fs::read_symlink("/proc/self/exe", error);
    if (error)
    {
        throw std::system_error(error, "Unable to resolve /proc/self/exe");
    }
    if (!executable.is_absolute() || executable.parent_path().empty())
    {
        throw std::runtime_error("The resolved executable path is not absolute");
    }
    return executable.parent_path().lexically_normal();
#else
    std::vector<wchar_t> buffer(1024);

    while (true)
    {
        SetLastError(ERROR_SUCCESS);
        auto length = GetModuleFileNameW(
            nullptr,
            buffer.data(),
            static_cast<DWORD>(buffer.size()));

        if (length == 0)
        {
            throw std::system_error(
                static_cast<int>(GetLastError()),
                std::system_category(),
                "Unable to resolve the executable path");
        }
        if (length < buffer.size())
        {
            auto executable = fs::path(std::wstring(buffer.data(), length));
            if (!executable.is_absolute() || executable.parent_path().empty())
            {
                throw std::runtime_error("The resolved executable path is not absolute");
            }
            return executable.parent_path().lexically_normal();
        }

        buffer.resize(buffer.size() * 2);
    }
#endif
}

#endif

std::filesystem::path bg2e::base::PlatformTools::defaultScenePath(const std::string& sceneName)
{
    namespace fs = std::filesystem;
    const fs::path name(sceneName);
    if (name.empty() || name.has_parent_path() || name == "." || name == ".." ||
        sceneName.find('\0') != std::string::npos)
    {
        return {};
    }

    const auto findScene = [&](const fs::path& base) -> fs::path
    {
        const auto directory = base / name;
        std::error_code error;
        return fs::is_regular_file(directory / (sceneName + ".json"), error) ? directory : fs::path{};
    };

    const auto app = applicationPath();
#ifdef BG2E_IS_MAC
    auto result = findScene(app / "Contents");
#else
    auto result = findScene(app);
#endif
#if defined(BG2E_IS_MAC) || defined(BG2E_IS_LINUX)
    if (result.empty())
    {
        return findScene(app.parent_path());
    }
#endif
    return result;
}

std::filesystem::path bg2e::base::PlatformTools::shaderPath()
{
    auto basePath = applicationPath();
#ifdef BG2E_IS_MAC
    basePath /= "Contents";
    basePath /= "Resources";
#endif
    return basePath / "shaders";
}

std::filesystem::path bg2e::base::PlatformTools::assetPath()
{
    auto basePath = applicationPath();
#ifdef BG2E_IS_MAC
    basePath /= "Contents";
    basePath /= "Resources";
#endif
    return basePath / "assets";
}

std::filesystem::path bg2e::base::PlatformTools::pluginPath()
{
    auto basePath = applicationPath();
#ifdef BG2E_IS_MAC
    basePath /= "Contents";
    basePath /= "Resources";
#endif
    return basePath / "plugins";
}

// macOS version of settingsPath is defined in PlatformTools.mm
#ifndef BG2E_IS_MAC

std::filesystem::path bg2e::base::PlatformTools::settingsPath()
{
    namespace fs = std::filesystem;
    std::filesystem::path basePath;
    auto appId = app::MainLoop::current()->appId();

#ifdef BG2E_IS_LINUX
    const char* home = getenv("HOME");
    if (!home)
    {
        struct passwd* pw = getpwuid(getuid());
        home = pw->pw_dir;
    }
    basePath = fs::path(home) / ".config" / appId;
#else
    // TODO: Implement this
    wchar_t path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT, path)))
    {
        basePath = fs::path(path) / appId;
    }
    else
    {
        char* home = getenv("USERPROFILE");
        basePath = home ? fs::path(home) / appId : fs::current_path() / appId;
    }
#endif

    try
    {
        fs::create_directories(basePath);
    }
    catch (std::runtime_error const&)
    {
        std::cerr << "Unable to create settings directory at path \"" << basePath << "\"" << std::endl;
    }
    return basePath;
}

std::filesystem::path bg2e::base::PlatformTools::homePath()
{
    namespace fs = std::filesystem;

#ifdef BG2E_IS_LINUX
    const char* home = getenv("HOME");
    if (!home)
    {
        struct passwd* pw = getpwuid(getuid());
        home = pw->pw_dir;
    }
    return fs::path(home);
#elif defined BG2E_IS_WINDOWS
    wchar_t path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROFILE, NULL, SHGFP_TYPE_CURRENT, path)))
    {
        return fs::path(path);
    }
    char* home = getenv("USERPROFILE");
    return home ? fs::path(home) : ".";
#else
#error "Unresolved platform"
#endif
}

std::filesystem::path bg2e::base::PlatformTools::documentsPath()
{
#ifdef BG2E_IS_LINUX
    const char* documents = g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS);
    return documents && *documents ? std::filesystem::path(documents) : homePath();
#else
    PWSTR documents = nullptr;
    const auto result = SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> path(documents, CoTaskMemFree);
    if (FAILED(result) || !path || !*path.get())
    {
        return homePath();
    }
    return std::filesystem::path(path.get());
#endif
}

#endif

std::filesystem::path bg2e::base::PlatformTools::defaultLibraryPath()
{
    const auto* loop = app::MainLoop::current();
    if (!loop || loop->mode() == app::ApplicationMode::Standalone)
    {
        return detail::standaloneLibraryPath(documentsPath());
    }
    if (!loop->sdkLibraryPath().empty())
    {
        return loop->sdkLibraryPath();
    }
    const auto host = applicationPath();
    if (loop->mode() == app::ApplicationMode::PackagedPlayer)
    {
#ifdef BG2E_IS_MAC
        return host / "Contents" / "Resources" / "library" / "library.json";
#else
        return host / "library" / "library.json";
#endif
    }
#ifdef BG2E_IS_MAC
    return detail::developmentLibraryPath(host.parent_path());
#else
    return detail::developmentLibraryPath(host);
#endif
}

#ifndef BG2E_IS_MAC

bool bg2e::base::PlatformTools::isFileManagerAvailable() noexcept
{
#if defined(BG2E_IS_WINDOWS)
    return WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP);
#elif defined(BG2E_IS_LINUX) && !defined(__ANDROID__)
    return true;
#else
    return false;
#endif
}

bool bg2e::base::PlatformTools::revealInFileManager(const std::filesystem::path& path) noexcept
{
    if (!isFileManagerAvailable())
    {
        return false;
    }

    try
    {
        namespace fs = std::filesystem;
        std::error_code error;
        if (path.empty())
        {
            return false;
        }
        const auto absolute = fs::absolute(path, error);
        if (error || !fs::is_regular_file(absolute, error) || error)
        {
            return false;
        }

#if defined(BG2E_IS_WINDOWS)
#if WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)
        const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE)
        {
            return false;
        }
        struct ComScope {
            bool ownsInitialization;

            ~ComScope()
            {
                if (ownsInitialization)
                {
                    CoUninitialize();
                }
            }
        };
        const ComScope com{SUCCEEDED(initialized)};
        PIDLIST_ABSOLUTE item = nullptr;
        const auto parsed = SHParseDisplayName(absolute.c_str(), nullptr, &item, 0, nullptr);
        const std::unique_ptr<std::remove_pointer_t<PIDLIST_ABSOLUTE>, decltype(&CoTaskMemFree)>
            selection(item, CoTaskMemFree);
        return SUCCEEDED(parsed) && selection &&
            SUCCEEDED(SHOpenFolderAndSelectItems(selection.get(), 0, nullptr, 0));
#else
        return false;
#endif
#elif defined(BG2E_IS_LINUX) && !defined(__ANDROID__)
        using Uri = std::unique_ptr<gchar, decltype(&g_free)>;
        const Uri fileUri(g_filename_to_uri(absolute.c_str(), nullptr, nullptr), g_free);
        if (!fileUri)
        {
            return false;
        }
        const std::unique_ptr<GDBusConnection, decltype(&g_object_unref)> bus(
            g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr), g_object_unref);
        if (bus)
        {
            const char* uris[]{fileUri.get(), nullptr};
            const std::unique_ptr<GVariant, decltype(&g_variant_unref)> reply(
                g_dbus_connection_call_sync(bus.get(), "org.freedesktop.FileManager1",
                    "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1", "ShowItems",
                    g_variant_new("(^ass)", uris, ""), G_VARIANT_TYPE_UNIT, G_DBUS_CALL_FLAGS_NONE,
                    1000, nullptr, nullptr),
                g_variant_unref);
            if (reply)
            {
                return true;
            }
        }
        const Uri folderUri(g_filename_to_uri(absolute.parent_path().c_str(), nullptr, nullptr), g_free);
        return folderUri && g_app_info_launch_default_for_uri(folderUri.get(), nullptr, nullptr);
#else
        return false;
#endif
    }
    catch (...)
    {
        return false;
    }
}

#endif
