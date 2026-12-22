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

#include "ProjectSettings.hpp"
#include "StageScene.hpp"

#include <bg2e/app/MainLoop.hpp>
#include <bg2e/db/scene.hpp>
#include <bg2e/json/JsonParser.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/utils/utils.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>

namespace bg2e_composer {
namespace fs = std::filesystem;
namespace {

using Json = bg2e::json::JsonNode;

struct Config {
    fs::path file;
    std::shared_ptr<Json> data;

    bool read(const fs::path& path)
    {
        file = path;
        std::error_code ec;
        if (!fs::is_regular_file(fs::symlink_status(file, ec)))
        {
            return false;
        }
        std::ifstream input(file, std::ios::binary);
        data = input ? bg2e::json::JsonParser(&input).parse() : nullptr;
        return data && data->isObject();
    }

    std::string field(const char* key) const
    {
        const auto& fields = data->objectValue();
        const auto it = fields.find(key);
        return it != fields.end() && it->second && it->second->isString() ? it->second->stringValue() : "";
    }
};

struct ConfigPair {
    Config source;
    Config deployed;
    fs::path directory;

    bool read(std::string& error)
    {
        error.clear();
        const auto* loop = bg2e::app::MainLoop::current();
        fs::path runtime;
        if (loop && loop->mode() == bg2e::app::ApplicationMode::SdkComposer)
        {
            directory = loop->sdkScenePath(&runtime);
        }
        const auto bin = runtime.parent_path().parent_path();
        if (directory.empty() || bin.filename() != "bin" || !deployed.read(runtime))
        {
            error = "Cannot read the SDK scene configuration. Run stage_scene.";
            return false;
        }
        // searchPath may point below content/scene. Locate the authored file
        // from bin/<configuration>, independently of the scene directory.
        const auto root = bin.parent_path() / "content/scene";
        if (!source.read(root / "scene-config.json"))
        {
            error = "Cannot read content/scene/scene-config.json.";
            return false;
        }
        const auto& fields = source.data->objectValue();
        const auto it = fields.find("searchPath");
        if (it != fields.end() && (!it->second || !it->second->isString()))
        {
            error = "Expected a relative searchPath in content/scene/scene-config.json.";
            return false;
        }
        const auto search = source.field("searchPath");
        const auto relative = fs::path(std::u8string(search.begin(), search.end()));
        std::error_code ec;
        if (relative.has_root_path() || search.find_first_of("\\:") != std::string::npos ||
            search.find('\0') != std::string::npos || !fs::is_directory(directory, ec) ||
            !fs::equivalent(root / relative, directory, ec))
        {
            error = "Scene directories do not match. Check searchPath and run stage_scene.";
            return false;
        }
        return true;
    }
};

// Reserve sibling paths on the destination filesystem for atomic replacement.
struct PendingConfig {
    fs::path scratch;

    ~PendingConfig()
    {
        if (!scratch.empty())
        {
            std::error_code ec;
            fs::remove(scratch / "new", ec);
            fs::remove(scratch / "original", ec);
            fs::remove(scratch, ec);
        }
    }

    bool prepare(Config& config, const ProjectSettings& settings)
    {
        std::error_code ec;
        const auto folder = config.file.parent_path() / (".bg2e-scene-settings-" + bg2e::utils::uniqueId());
        if (!fs::create_directory(folder, ec))
        {
            return false;
        }
        scratch = folder;
        auto& fields = config.data->objectValue();
        fields["defaultEditScene"] = std::make_shared<Json>(settings.editor);
        fields["defaultSimulationScene"] = std::make_shared<Json>(settings.player);
        std::ofstream out(scratch / "new", std::ios::binary);
        out << config.data->toString() << '\n';
        out.close();
        return bool(out);
    }
};

}

bool ProjectSettings::load()
{
    directory.clear();
    ConfigPair pair;
    if (!pair.read(error))
    {
        return false;
    }
    directory = pair.directory;
    editor = pair.source.field("defaultEditScene");
    player = pair.source.field("defaultSimulationScene");
    return true;
}

bool ProjectSettings::apply()
{
    ConfigPair pair;
    if (!pair.read(error))
    {
        return false;
    }
    const auto names = bg2e::scene::Scene::projectScenes();
    if (directory != pair.directory || !std::ranges::binary_search(names, editor) ||
        !std::ranges::binary_search(names, player))
    {
        error = "Refresh the list and choose two existing scenes.";
        return false;
    }
    PendingConfig authored;
    PendingConfig runtime;
    std::error_code ec;
    if (!authored.prepare(pair.source, *this) || !runtime.prepare(pair.deployed, *this) ||
        !fs::copy_file(pair.deployed.file, runtime.scratch / "original", ec))
    {
        error = "Cannot prepare scene settings. Check write permissions.";
        return false;
    }
    fs::rename(runtime.scratch / "new", pair.deployed.file, ec);
    if (ec)
    {
        error = "Cannot update the runtime configuration. " + ec.message();
        return false;
    }
    fs::rename(authored.scratch / "new", pair.source.file, ec);
    if (ec)
    {
        error = "Cannot update the project configuration. " + ec.message();
        fs::rename(runtime.scratch / "original", pair.deployed.file, ec);
        if (ec)
        {
            error += " Runtime rollback failed. Run stage_scene.";
        }
        return false;
    }
    return true;
}

std::string ProjectSettings::nameError(const std::string& name) const
{
    if (name.empty() || name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")
        != std::string::npos)
    {
        return "Use letters A-Z, digits and underscores only.";
    }
    auto upper = name;
    for (auto& c : upper)
    {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    if (upper == "CON" || upper == "PRN" || upper == "AUX" || upper == "NUL" ||
        (upper.size() == 4 && (upper.starts_with("COM") || upper.starts_with("LPT")) &&
            upper.back() >= '1' && upper.back() <= '9'))
    {
        return "This name is reserved on Windows.";
    }
    std::error_code ec;
    if (fs::exists(directory / name, ec))
    {
        return "A file or folder with this name already exists.";
    }
    return ec ? ec.message() : "";
}

bool ProjectSettings::createScene(const std::string& name)
{
    ConfigPair pair;
    if (!pair.read(error))
    {
        return false;
    }
    if (directory != pair.directory)
    {
        error = "The scene directory changed. Refresh the settings.";
        return false;
    }
    error = nameError(name);
    if (!error.empty())
    {
        return false;
    }

    const auto root = StageScene::projectSceneRoot();
    const auto folder = directory / name;
    const auto document = folder / (name + ".json");
    std::error_code ec;
    if (!fs::create_directory(folder, ec))
    {
        error = ec ? ec.message() : "This scene already exists.";
        return false;
    }
    bg2e::db::SceneSaveReport report;
    const bool saved = bg2e::db::saveSceneReferences(root.get(), document, nullptr, report);
    if (!saved || !report.warnings.empty())
    {
        error = saved ? report.warnings.front() : report.error;
        if (saved)
        {
            fs::remove(document, ec);
        }
        fs::remove(folder, ec);
        return false;
    }
    return true;
}

}
