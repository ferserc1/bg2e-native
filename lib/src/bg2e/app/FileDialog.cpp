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

#include <bg2e/app/FileDialog.hpp>
#include <bg2e/app/Preferences.hpp>
#include <bg2e/base/PlatformTools.hpp>

#include <iostream>

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdocumentation"
#endif

#include <nfd.hpp>

#ifdef __clang__
#pragma clang diagnostic pop
#endif

namespace bg2e::app {

FileDialog::FileFilters FileDialog::imageFilters{
    {"Images", "jpg,jpeg,png,bmp,webp"}};

void FileDialog::test()
{
    NFD::Guard nfdGuard;

    NFD::UniquePath outPath;

    nfdfilteritem_t filterItem[1] = {{"bg2e model files", "bg2,vwglb"}};

    nfdresult_t result = NFD::OpenDialog(outPath, filterItem, 1);
    if (result == NFD_OKAY)
    {
        std::cout << "Success!" << std::endl
                  << outPath.get() << std::endl;
    }
    else if (result == NFD_CANCEL)
    {
        std::cout << "User pressed cancel." << std::endl;
    }
    else
    {
        std::cout << "Error: " << NFD::GetError() << std::endl;
    }
}

std::filesystem::path FileDialog::openFile()
{
    if (_filters.size() == 0)
    {
        throw std::runtime_error("FileDialog::openFile(): No filters specified");
    }

    Preferences prefs;
    auto lastPath = prefs.get<std::string>("fileDialog.lastOpenPath", "");

    NFD::Guard nfdGuard;

    NFD::UniquePath outPath;

    nfdfilteritem_t* filters = new nfdfilteritem_t[_filters.size()];
    size_t i = 0;
    for (auto& f : _filters)
    {
        filters[i].name = f.first.c_str();
        filters[i].spec = f.second.c_str();

        ++i;
    }
    std::filesystem::path result;
    const char* defaultPath = lastPath.empty() ? nullptr : lastPath.c_str();
    nfdresult_t nfdResult = NFD::OpenDialog(outPath, filters, static_cast<nfdfiltersize_t>(_filters.size()), defaultPath);

    if (nfdResult == NFD_OKAY)
    {
        result = outPath.get();
        prefs.set("fileDialog.lastOpenPath", result.parent_path().string());
    }
    else if (nfdResult != NFD_CANCEL)
    {
        throw std::runtime_error("Error opening file dialog:" + std::string(NFD::GetError()));
    }

    delete[] filters;
    return result;
}

std::filesystem::path FileDialog::saveFile()
{
    if (_filters.size() == 0)
    {
        throw std::runtime_error("FileDialog::openFile(): No filters specified");
    }

    Preferences prefs;
    auto lastPath = prefs.get<std::string>("fileDialog.lastSavePath", "");

    NFD::Guard nfdGuard;

    NFD::UniquePath outPath;

    nfdfilteritem_t* filters = new nfdfilteritem_t[_filters.size()];
    size_t i = 0;
    for (auto& f : _filters)
    {
        filters[i].name = f.first.c_str();
        filters[i].spec = f.second.c_str();

        ++i;
    }
    std::filesystem::path result;
    const char* defaultPath = lastPath.empty() ? nullptr : lastPath.c_str();
    nfdresult_t nfdResult = NFD::SaveDialog(outPath, filters, static_cast<nfdfiltersize_t>(_filters.size()), defaultPath);

    if (nfdResult == NFD_OKAY)
    {
        result = outPath.get();
        prefs.set("fileDialog.lastSavePath", result.parent_path().string());
    }
    else if (nfdResult != NFD_CANCEL)
    {
        throw std::runtime_error("Error opening file dialog:" + std::string(NFD::GetError()));
    }

    delete[] filters;
    return result;
}

std::filesystem::path FileDialog::pickFolder()
{
    return pickFolder({});
}

std::filesystem::path FileDialog::pickFolder(const std::filesystem::path& initialDirectory)
{
    Preferences prefs;
    auto lastPath = initialDirectory.empty() ? prefs.get<std::string>("fileDialog.lastFolderPath", "") : initialDirectory.string();

    NFD::Guard nfdGuard;

    NFD::UniquePath outPath;
    std::filesystem::path result;

    const char* defaultPath = lastPath.empty() ? nullptr : lastPath.c_str();
    nfdresult_t nfdResult = NFD::PickFolder(outPath, defaultPath);
    if (nfdResult == NFD_OKAY)
    {
        result = outPath.get();
        prefs.set("fileDialog.lastFolderPath", result.string());
    }
    else if (nfdResult != NFD_CANCEL)
    {
        throw std::runtime_error("Error picking directory: " + std::string(NFD::GetError()));
    }

    return result;
}

void FileDialog::setFilters(const FileFilters& filters)
{
    _filters = filters;
}

std::filesystem::path FileDialog::getOpenFilePath(const FileFilters& filters)
{
    FileDialog fd;
    fd.setFilters(filters);
    return fd.openFile();
}

std::vector<std::filesystem::path> FileDialog::getOpenFilePaths(const FileFilters& filters)
{
    if (filters.empty())
    {
        throw std::invalid_argument("No file dialog filters specified");
    }
    Preferences prefs;
    const auto lastPath = prefs.get<std::string>("fileDialog.lastOpenPath", "");
    NFD::Guard guard;
    NFD::UniquePathSet paths;
    std::vector<nfdfilteritem_t> native;
    for (const auto& [name, spec] : filters)
    {
        native.push_back({name.c_str(), spec.c_str()});
    }
    const auto result = NFD::OpenDialogMultiple(paths, native.data(), static_cast<nfdfiltersize_t>(native.size()),
        lastPath.empty() ? nullptr : lastPath.c_str());
    if (result == NFD_CANCEL)
    {
        return {};
    }
    nfdpathsetsize_t count = 0;
    if (result != NFD_OKAY || NFD::PathSet::Count(paths, count) != NFD_OKAY)
    {
        throw std::runtime_error(std::string("Error opening file dialog: ") + NFD::GetError());
    }
    std::vector<std::filesystem::path> files;
    files.reserve(count);
    for (nfdpathsetsize_t index = 0; index < count; ++index)
    {
        NFD::UniquePathSetPath path;
        if (NFD::PathSet::GetPath(paths, index, path) != NFD_OKAY)
        {
            throw std::runtime_error(std::string("Error reading file selection: ") + NFD::GetError());
        }
        files.emplace_back(path.get());
    }
    if (!files.empty())
    {
        prefs.set("fileDialog.lastOpenPath", files.front().parent_path().string());
    }
    return files;
}

std::filesystem::path FileDialog::getSaveFilePath(const FileFilters& filters)
{
    FileDialog fd;
    fd.setFilters(filters);
    return fd.saveFile();
}

std::filesystem::path FileDialog::getPickFolderPath()
{
    FileDialog fd;
    return fd.pickFolder();
}

}
