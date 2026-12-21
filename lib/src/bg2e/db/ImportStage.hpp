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

#include <bg2e/utils/utils.hpp>

#include <filesystem>
#include <stdexcept>
#include <vector>

namespace bg2e::db::detail {
namespace fs = std::filesystem;

class ImportStage {
  public:
    explicit ImportStage(const fs::path& directory) : _directory(directory)
    {
        if (fs::is_symlink(directory))
        {
            throw std::runtime_error("Library resource directory is a symbolic link");
        }
        const bool created = fs::create_directories(directory);
        try
        {
            do
            {
                _stage = directory / ("library-import-" + utils::uniqueId());
            }
            while (!fs::create_directory(_stage));
        }
        catch (...)
        {
            if (created)
            {
                std::error_code ignored;
                fs::remove(directory, ignored);
            }
            throw;
        }
        _createdDirectory = created;
    }

    ~ImportStage()
    {
        std::error_code ignored;
        for (std::size_t index = 0; index < _published; ++index)
        {
            fs::remove_all(_destinations[index], ignored);
        }
        fs::remove_all(_stage, ignored);
        if (_createdDirectory)
        {
            fs::remove(_directory, ignored);
        }
    }

    const fs::path& path() const { return _stage; }

    void publish(const std::vector<fs::path>& folders)
    {
        _destinations.reserve(folders.size());
        for (const auto& folder : folders)
        {
            _destinations.push_back(_directory / folder);
        }
        for (std::size_t index = 0; index < folders.size(); ++index)
        {
            const auto& destination = _destinations[index];
            if (!fs::create_directory(destination))
            {
                throw std::runtime_error("Library import destination already exists: " + destination.string());
            }
            ++_published;
            std::vector<fs::path> stagedEntries;
            for (const auto& entry : fs::directory_iterator(_stage / folders[index]))
            {
                stagedEntries.push_back(entry.path());
            }
            for (const auto& entry : stagedEntries)
            {
                fs::rename(entry, destination / entry.filename());
            }
        }
    }

    void keepPublished() noexcept { _published = 0; }

  private:
    fs::path _directory;
    fs::path _stage;
    std::vector<fs::path> _destinations;
    std::size_t _published = 0;
    bool _createdDirectory = false;
};

}
