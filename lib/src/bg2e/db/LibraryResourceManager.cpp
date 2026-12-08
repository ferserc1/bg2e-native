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

#include <bg2e/db/LibraryResourceManager.hpp>
#include <bg2e/utils/MaterialModifierDraft.hpp>

#include "LibraryStorage.hpp"
#include "ModelDependencies.hpp"
#include "../lib/LibraryPaths.hpp"

#include <stdexcept>
#include <utility>

namespace bg2e::db {
namespace fs = std::filesystem;
using namespace bg2e::lib;
using db::detail::resourceDirectory;
using db::detail::validRelativeFile;

namespace {

class ResourceReview {
  public:
    ResourceReview(const fs::path& directory, LibraryResourceAnalysis& analysis)
        : _directory(directory), _analysis(analysis)
    {
    }

    void collect(const NodeList& list)
    {
        for (std::size_t index = 0; index < list.size(); ++index)
        {
            const auto& node = list.at(index);
            add(node.icon().path());
            switch (node.type())
            {
            case NodeType::Group:
                collect(static_cast<const GroupNode&>(node).children());
                break;
            case NodeType::Model:
                addModel(static_cast<const ModelNode&>(node).file());
                break;
            case NodeType::Material:
                for (const auto& field : utils::MaterialModifierDraft::fields())
                {
                    if (const auto* texture = static_cast<const MaterialNode&>(node).textureReference(field.name))
                    {
                        add(texture->path());
                    }
                }
                break;
            }
        }
    }

    void finish(bool scanFiles)
    {
        _analysis.resources.assign(_resources.begin(), _resources.end());
        _analysis.missingResources.assign(_missing.begin(), _missing.end());
        if (!scanFiles)
        {
            return;
        }
        std::error_code error;
        if (fs::exists(_directory, error) && !error)
        {
            scan(_directory);
        }
        else if (error)
        {
            warning(_directory, error.message());
        }
        std::sort(_analysis.unusedFiles.begin(), _analysis.unusedFiles.end(),
            [](const auto& left, const auto& right)
            {
                return left.path < right.path;
            });
    }

  private:
    void warning(const fs::path& path, const std::string& message)
    {
        auto relative = path.lexically_relative(_directory);
        _analysis.warnings.push_back((relative.empty() ? path : relative).generic_string() + ": " + message);
    }

    void add(const fs::path& path)
    {
        if (path.empty())
        {
            return;
        }
        const auto absolute = _directory / path;
        if (!_inspected.insert(absolute).second)
        {
            return;
        }
        const auto relative = absolute.lexically_normal().lexically_relative(_directory);
        if (relative.empty())
        {
            warning(absolute, "Resource path is on a different filesystem root");
            return;
        }
        _resources.insert(relative);
        if (absolute.native().find(fs::path::value_type{}) != fs::path::string_type::npos)
        {
            _missing.insert(relative);
            warning(absolute, "Invalid resource path");
            return;
        }

        std::error_code error;
        const auto resolved = fs::canonical(absolute, error);
        if (error || !fs::is_regular_file(resolved, error))
        {
            _missing.insert(relative);
            warning(absolute, error ? error.message() : "Resource is not a regular file");
            return;
        }
        if (lib::detail::insideDirectory(_directory, resolved))
        {
            _used.insert(resolved);
        }
        else
        {
            warning(absolute, "Resource is outside the library resource directory");
        }
    }

    void addModel(const ResourceReference& reference)
    {
        // Keep the authored model path even if the file is absent. Inspect
        // each accessible source just once, using its authored parent for sidecars.
        add(reference.path());
        try
        {
            const auto source = reference.resolvedPath();
            if (source.empty() || !_models.insert(source).second)
            {
                return;
            }
            if (!db::detail::hasModelDependencyReader(db::detail::lowercaseExtension(source)))
            {
                warning(_directory / reference.path(), "Unsupported model dependency format");
                return;
            }
            std::vector<std::string> warnings;
            const auto model = (_directory / reference.path()).lexically_normal();
            for (const auto& file : db::detail::readModelFiles(model, &warnings))
            {
                add(file);
            }
            for (const auto& message : warnings)
            {
                warning(model, message);
            }
        }
        catch (const std::exception& error)
        {
            warning(_directory / reference.path(), error.what());
        }
    }

    void scan(const fs::path& directory)
    {
        std::error_code error;
        fs::directory_iterator entries(directory, error);
        if (error)
        {
            warning(directory, error.message());
            return;
        }
        for (const fs::directory_iterator end; entries != end; entries.increment(error))
        {
            const auto path = entries->path();
            const auto status = entries->symlink_status(error);
            if (error)
            {
                warning(path, error.message());
            }
            else if (fs::is_symlink(status))
            {
                warning(path, "Symbolic link excluded from cleanup");
            }
            else if (fs::is_directory(status))
            {
                scan(path);
            }
            else if (fs::is_regular_file(status))
            {
                const auto canonical = fs::canonical(path, error);
                if (error)
                {
                    warning(path, error.message());
                }
                else if (!_used.contains(canonical))
                {
                    auto bytes = fs::file_size(path, error);
                    if (error)
                    {
                        warning(path, error.message());
                        bytes = 0;
                    }
                    _analysis.unusedFiles.push_back({path.lexically_relative(_directory), bytes});
                }
            }
        }
        if (error)
        {
            warning(directory, error.message());
        }
    }

    fs::path _directory;
    LibraryResourceAnalysis& _analysis;
    std::set<fs::path> _resources;
    std::set<fs::path> _missing;
    std::set<fs::path> _inspected;
    std::set<fs::path> _used;
    std::set<fs::path> _models;
};

std::set<fs::path> unusedPaths(const LibraryResourceAnalysis& analysis)
{
    std::set<fs::path> paths;
    for (const auto& entry : analysis.unusedFiles)
    {
        paths.insert(entry.path);
    }
    return paths;
}

}

LibraryResourceAnalysis LibraryResourceManager::analyze(const fs::path& libraryPath)
{
    LibraryResourceAnalysis result;
    result.libraryPath = fs::absolute(libraryPath).lexically_normal();
    const auto loaded = loadLibrary(result.libraryPath);
    for (const auto& warning : loaded.warnings)
    {
        result.warnings.push_back(warning.message);
    }

    const auto directory = resourceDirectory(result.libraryPath);
    std::error_code error;
    const bool symbolicRoot = fs::is_symlink(directory, error);
    if (symbolicRoot)
    {
        result.warnings.push_back("Symbolic link excluded from cleanup: " + directory.string());
    }
    const auto canonical = fs::weakly_canonical(directory, error);
    if (error)
    {
        result.warnings.push_back("Cannot inspect library resources: " + error.message());
        return result;
    }
    ResourceReview review(canonical, result);
    review.collect(loaded.library.root());
    review.finish(!symbolicRoot);
    return result;
}

LibraryCleanupPlan LibraryResourceManager::createCleanupPlan(const LibraryResourceAnalysis& analysis,
    const std::vector<fs::path>& selectedFiles)
{
    const std::set<fs::path> selection(selectedFiles.begin(), selectedFiles.end());
    const auto unused = unusedPaths(analysis);
    for (const auto& file : selection)
    {
        if (!validRelativeFile(file) || !unused.contains(file))
        {
            throw std::invalid_argument("Cleanup selection is not a reviewed unused file: " + file.generic_string());
        }
    }
    LibraryCleanupPlan plan;
    plan._analysis = analysis;
    plan._selectedFiles.assign(selection.begin(), selection.end());
    return plan;
}

LibraryCleanupResult LibraryResourceManager::executeCleanup(const LibraryCleanupPlan& plan)
{
    LibraryCleanupResult result;
    if (plan._selectedFiles.empty())
    {
        return result;
    }
    const auto current = analyze(plan._analysis.libraryPath);
    const auto unused = unusedPaths(current);
    const auto directory = resourceDirectory(current.libraryPath);
    std::error_code directoryError;
    const auto canonicalDirectory = fs::weakly_canonical(directory, directoryError);
    result.deleted.reserve(plan._selectedFiles.size());
    result.errors.reserve(plan._selectedFiles.size());
    for (const auto& file : plan._selectedFiles)
    {
        try
        {
            auto deleted = file;
            const auto target = canonicalDirectory / file;
            if (directoryError || !unused.contains(file) || !fs::is_regular_file(fs::symlink_status(target)) ||
                fs::canonical(target) != target)
            {
                throw std::runtime_error("Resource is no longer an unused local file");
            }
            if (!fs::remove(target))
            {
                throw std::runtime_error("Could not remove resource");
            }
            result.deleted.push_back(std::move(deleted));
        }
        catch (const std::exception& error)
        {
            result.errors.push_back(file.generic_string() + ": " + error.what());
        }
    }
    return result;
}

}
