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

#include <RequiredPlugin.hpp>

#include <bg2e/db/LibraryResourceManager.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/db/scene_path.hpp>
#include <bg2e/db/SceneResourceManager.hpp>
#include <bg2e/db/scene.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/Scene.hpp>

#include <filesystem>
#include <iostream>
#include <string_view>

namespace application {

inline void checkPackageLibrary()
{
    const auto catalog = bg2e::db::LibraryResolver().snapshot();
    if (!catalog)
    {
        throw std::runtime_error("Package verification requires the packaged Player catalog");
    }
    auto root = catalog->path().parent_path().parent_path();
#if defined(BG2E_IS_MAC)
    root = root.parent_path();
#elif defined(BG2E_IS_LINUX)
    if (root.filename() == "bin" && !std::filesystem::is_directory(root / "scene"))
    {
        root = root.parent_path();
    }
#endif
    bg2e::db::LibraryResourceManager::verifyPackage(catalog->path(), root / "scene");
}

inline void checkPackageScene()
{
    const auto folder = bg2e::scene::Scene::defaultSimulationScenePath();
    if (folder.empty())
    {
        throw std::runtime_error("Missing packaged defaultSimulationScene");
    }
    const auto document = bg2e::db::resolveSceneLoadPath(folder);
    const auto analysis = bg2e::db::SceneResourceManager::analyze(document);
    if (!analysis.externalResources.empty())
    {
        throw std::runtime_error("External scene resource: " + analysis.externalResources.front().string());
    }
    for (const auto& warning : analysis.warnings)
    {
        // The resource inspector only understands built-in component schemas.
        // Keep the entire scene folder for registered application components.
        constexpr std::string_view prefix = "Unsupported component: ";
        const auto end = warning.find(';', prefix.size());
        if (warning.starts_with(prefix) && end != std::string::npos &&
            bg2e::scene::ComponentFactoryRegistry::get().contains(warning.substr(prefix.size(), end - prefix.size())))
        {
            std::cerr << warning << '\n';
            continue;
        }
        throw std::runtime_error(warning);
    }
    const auto scene = bg2e::db::loadScene(document);
    if (!scene->configuredMainCamera()->projection())
    {
        throw std::runtime_error("The packaged scene requires a camera projection.");
    }
}

inline int verifyPackage()
{
    auto& manager = bg2e::plugin::PluginManager::get();
    const auto session = manager.beginSession();
    int result = 1;
    try
    {
        const auto scan = manager.discover(session);
        if (scan.status != bg2e::plugin::LoadStatus::Loaded || scan.files.size() != 1 ||
            !scan.files.front().loaded())
        {
            for (const auto& file : scan.files)
            {
                std::cerr << file.path << " " << file.message << '\n';
                for (const auto& error : file.errors)
                {
                    std::cerr << error << '\n';
                }
            }
            throw std::runtime_error("Expected exactly one loadable application module. " + scan.message);
        }
        requirePlugin();
        checkPackageLibrary();
        checkPackageScene();
        result = 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Package verification failed: " << error.what() << '\n';
    }
    catch (...)
    {
        std::cerr << "Package verification failed with an unknown exception.\n";
    }

    // The local graph and its plugin components must be gone before shutdown.
    manager.finishSession(session, result == 0 ? bg2e::plugin::UnloadReason::Shutdown
        : bg2e::plugin::UnloadReason::StartupFailure);
    manager.collect();
    if (result == 0)
    {
        std::cout << "Verified application plugin " << APPLICATION_PLUGIN_ID << '\n';
    }
    return result;
}

}
