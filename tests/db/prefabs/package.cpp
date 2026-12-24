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

#include <bg2e/db/PrefabPackage.hpp>
#include <bg2e/base/Texture.hpp>
#include <bg2e/utils/utils.hpp>

#include <fstream>
#include <iterator>

namespace bg2e::db::tests {
namespace {
namespace fs = std::filesystem;

std::string bytes(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

bool exercisePackage(const fs::path& root, const fs::path& fixtures)
{
    using json::JSON;
    using json::JsonList;
    using json::JsonObject;
    const auto destination = root / "Chair";
    const auto document = destination / "Chair.bg2prefab";
    const auto a = root / "a" / "map.png";
    const auto b = root / "b" / "map.png";
    std::error_code ec;
    fs::create_directory(a.parent_path(), ec);
    fs::create_directory(b.parent_path(), ec);
    std::ofstream(a) << "first";
    std::ofstream(b) << "second";
    std::ofstream(root / "font.ttf") << "font";
    std::ofstream(root / "OFL.txt") << "notice";

    SceneSaveReport report;
    const auto needsConfirmation = [&](const fs::path& selection, bool expected)
    {
        detail::PrefabPackage package(report, {});
        return package.begin(selection) && package.needsFolderConfirmation() == expected;
    };
    const auto single = root / "Single";
    const auto singleFile = single / "Single.bg2prefab";
    auto anchor = readPrefabDocument(fixtures / "Anchor", report.error);
    if (!anchor || !needsConfirmation(single, false) ||
        !writePrefabDocument(anchor, single, report.error) || !needsConfirmation(singleFile, false) ||
        !needsConfirmation(single, true) || !needsConfirmation(root / "Single.bg2prefab", true))
    {
        return false;
    }
    const auto before = bytes(singleFile);
    std::ofstream(single / "texture.png") << "retained";
    if (!needsConfirmation(singleFile, true) || bytes(singleFile) != before ||
        bytes(single / "texture.png") != "retained")
    {
        return false;
    }

    auto save = [&](const fs::path& input, bool extra, bool cancel, bool change)
    {
        bool stopped = false;
        int progress = -1;
        detail::PrefabPackage package(report, [&](const std::string&, int done, int total)
        {
            if (done < progress || total != 5)
            {
                stopped = true;
            }
            progress = done;
            if (done == 4)
            {
                stopped = stopped || cancel;
                if (change)
                {
                    std::ofstream(destination / "concurrent.txt") << "other";
                }
            }
        }, [&]()
        {
            return stopped;
        });
        if (!package.begin(root / "Chair.bg2prefab"))
        {
            return false;
        }
        detail::PrefabSnapshot snapshot;
        snapshot.base = package.base();
        snapshot.document = readPrefabDocument(fixtures / "Anchor", report.error);
        if (!snapshot.document)
        {
            return false;
        }
        auto& components = snapshot.document->objectValue().at("scene")->listValue().at(0)
            ->objectValue().at("components")->listValue();
        snapshot.images["pending/0"].source = std::make_shared<base::Texture>(input);
        components.push_back(JSON(JsonObject{{"type", JSON("Text")},
            {"material", JSON(JsonObject{{"normalTexture", JSON("pending/0")},
                {"roughnessTexture", JSON(input.generic_string())}})}}));
        if (extra)
        {
            components.push_back(JSON(JsonObject{{"type", JSON("Environment")},
                {"equirectangularTexture", JSON(b.generic_string())}}));
            auto font = JSON(JsonObject{{"path", JSON((root / "font.ttf").generic_string())}});
            components.push_back(JSON(JsonObject{{"type", JSON("TextFonts")},
                {"fonts", JSON(JsonList{font})}}));
        }
        return package.prepareImages(snapshot) && package.stage(snapshot) && package.commit() && progress == 5;
    };
    if (!save(a, true, false, false) || bytes(destination / "map.png") != "first" ||
        bytes(destination / "map-2.png") != "second" || bytes(destination / "OFL.txt") != "notice" ||
        bytes(destination / "font.ttf") != "font" || fs::exists(destination / "map-3.png"))
    {
        return false;
    }
    const auto original = bytes(document);
    if (original.empty() || original.find("pending/") != std::string::npos ||
        original.find(root.generic_string()) != std::string::npos ||
        save(root / "missing.png", false, false, false) || report.error.empty() ||
        save(a, false, true, false) || report.error.empty() || bytes(document) != original ||
        save(a, false, false, true) || bytes(destination / "concurrent.txt") != "other" ||
        bytes(document) != original)
    {
        return false;
    }

    // Exercise the real two-rename operation with a missing second source.
    auto scratch = root / "rollback";
    if (!fs::create_directory(scratch, ec) ||
        detail::publishPrefabDirectory(scratch / "missing", destination, true, scratch, report.error) ||
        !report.error.starts_with("Cannot publish prefab:") || bytes(document) != original ||
        bytes(destination / "map.png") != "first")
    {
        return false;
    }
    const auto nested = destination / "nested" / "map.png";
    fs::create_directory(nested.parent_path(), ec);
    fs::rename(destination / "map.png", nested, ec);
    return !ec && save(nested, false, false, false) && bytes(nested) == "first" &&
        bytes(document).find("nested/map.png") != std::string::npos &&
        !fs::exists(destination / "map-2.png") && !fs::exists(destination / "font.ttf") &&
        !fs::exists(destination / "OFL.txt") && !fs::exists(destination / "concurrent.txt");
}
}

// Engine-side probe. Pass an existing scratch directory and doc/api/db/fixtures.
bool runPrefabPackageProbe(const std::filesystem::path& parent, const std::filesystem::path& fixtures)
{
    std::error_code ec;
    const auto root = std::filesystem::canonical(parent, ec) / utils::uniqueId();
    if (ec || !std::filesystem::create_directory(root, ec))
    {
        return false;
    }
    const bool passed = exercisePackage(root, fixtures);
    std::filesystem::remove_all(root, ec);
    return passed && !ec;
}

}
