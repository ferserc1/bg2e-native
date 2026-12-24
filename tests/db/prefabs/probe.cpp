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

#include <bg2e/db/prefab.hpp>
#include <bg2e/db/scene_path.hpp>
#include <bg2e/utils/utils.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
namespace fs = std::filesystem;
using namespace bg2e;

bool check(bool condition, const char* message, const std::string& error)
{
    if (!condition)
    {
        std::cerr << message << " (" << error << ")\n";
    }
    return condition;
}

bool run(const fs::path& base, const fs::path& fixtures)
{
    using Kind = db::PrefabDestination;
    std::string error;
    const auto chair = base / "Chair";
    const auto file = chair / "Chair.bg2prefab";
    for (const auto& selection : {chair, base / "Chair.bg2prefab", file})
    {
        const auto target = db::inspectPrefabSaveTarget(selection, error);
        if (!check(error.empty() && target.path == file && target.pathChanged == (selection != file) &&
            target.destination == Kind::NewDirectory && !fs::exists(chair), "Resolve without creating", error))
        {
            return false;
        }
    }
    if (!check(db::resolvePrefabSavePath(base / "A.B", error) == base / "A.B" / "A.B.bg2prefab" &&
        db::resolvePrefabSavePath({}, error).empty() && !error.empty(), "Dotted and empty names", error))
    {
        return false;
    }
    if (!check(db::resolveSceneSavePath(base / "Chair", db::SceneArtifactType::Prefab) == base / "Chair.json" &&
        db::resolveSceneSavePath(base / "Chair") == chair / "Chair.json", "Legacy naming", error))
    {
        return false;
    }

    std::vector<int> updates;
    const auto progress = [&](const std::string&, int done, int total)
    {
        updates.push_back(total == 3 ? done : -1);
    };
    const std::vector<int> expected{0, 1, 2, 3};
    auto anchor = db::readPrefabDocument(fixtures / "Anchor" / "", error, progress);
    if (!check(anchor && updates == expected &&
        db::readPrefabDocument(fixtures / "Triangles" / "Triangles.bg2prefab", error),
        "Read both camera-free documents", error))
    {
        return false;
    }
    auto& components = anchor->objectValue().at("scene")->listValue().at(0)->objectValue().at("components")->listValue();
    components.push_back(json::JSON(json::JsonObject{
        {"type", json::JSON("UnavailablePlugin")},
        {"payload", json::JSON(json::JsonList{json::JSON("line\n\"two\""), json::JSON(false)})}
    }));
    updates.clear();
    if (!check(db::writePrefabDocument(anchor, chair, error, progress) && updates == expected &&
        fs::is_regular_file(file), "Create document", error))
    {
        return false;
    }
    std::ofstream(chair / "keep.txt") << "keep";
    const auto saved = db::readPrefabDocument(file, error);
    if (!check(saved && saved->serialize() == anchor->serialize() &&
        db::inspectPrefabSaveTarget(chair, error).destination == Kind::ExistingPrefab &&
        db::writePrefabDocument(saved, file, error) && fs::file_size(chair / "keep.txt") == 4,
        "Preserve unknown components and sidecars", error))
    {
        return false;
    }
    anchor->objectValue().at("version")->objectValue()["major"] = json::JSON(2);
    if (!check(!db::writePrefabDocument(anchor, file, error) && !error.empty() &&
        db::readPrefabDocument(file, error), "Invalid save leaves existing file intact", error))
    {
        return false;
    }

    const auto other = base / "Other";
    fs::create_directory(other);
    if (!check(db::inspectPrefabSaveTarget(other, error).destination == Kind::EmptyDirectory,
        "Empty destination", error))
    {
        return false;
    }
    const auto wrong = other / "Wrong.bg2prefab";
    fs::copy_file(file, wrong);
    if (!check(db::resolvePrefabLoadPath(wrong, error).empty() &&
        db::inspectPrefabSaveTarget(other, error).destination == Kind::UnrelatedContent &&
        !db::writePrefabDocument(saved, other, error) && fs::exists(wrong),
        "Wrong name and unrelated content", error))
    {
        return false;
    }
    const auto otherFile = other / "Other.bg2prefab";
    const auto duplicate = std::string(R"({"scene":[],)") + saved->serialize().substr(1);
    const auto badEncoding = std::string("{\"bad\":\"\xff\",") + saved->serialize().substr(1);
    for (const auto& invalid : {anchor->serialize(), saved->serialize() + "!", std::string("{}"), duplicate, badEncoding})
    {
        std::ofstream(otherFile) << invalid;
        if (!check(!db::readPrefabDocument(other, error) && !error.empty() &&
            db::inspectPrefabSaveTarget(other, error).destination == Kind::UnrelatedContent,
            "Unsupported or malformed existing file", error))
        {
            return false;
        }
    }
    std::error_code ec;
    fs::create_directory_symlink(chair, base / "Alias", ec);
    if (!ec && !check(db::resolvePrefabLoadPath(base / "Alias", error).empty() &&
        db::inspectPrefabSaveTarget(base / "Alias", error).destination == Kind::Invalid, "Directory link", error))
    {
        return false;
    }
    fs::create_directory(base / "Link");
    const auto link = base / "Link" / "Link.bg2prefab";
    fs::create_symlink(file, link, ec);
    return ec || check(db::resolvePrefabLoadPath(link, error).empty() &&
        !db::writePrefabDocument(saved, link, error) && fs::is_symlink(link), "Document link", error);
}

}

int main(int argc, char** argv)
{
    if (argc != 3)
    {
        std::cerr << "Usage: prefab_probe EXISTING_SCRATCH_DIRECTORY doc/api/db/fixtures\n";
        return 1;
    }
    std::error_code ec;
    const auto base = std::filesystem::canonical(argv[1], ec) / ("prefab-" + bg2e::utils::uniqueId());
    if (ec || !std::filesystem::create_directory(base, ec))
    {
        std::cerr << "Cannot create scratch directory: " << ec.message() << '\n';
        return 1;
    }
    std::cout << "Retained fixtures in " << base << '\n';
    return run(base, argv[2]) ? 0 : 1;
}
