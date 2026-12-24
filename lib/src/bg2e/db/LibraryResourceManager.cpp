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
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/utils/MaterialModifierDraft.hpp>

#include "LibraryStorage.hpp"
#include "ModelDependencies.hpp"
#include "PrefabConversion.hpp"
#include "PrefabImport.hpp"
#include "../lib/LibraryPaths.hpp"

#include <map>
#include <stdexcept>
#include <utility>

namespace bg2e::db {
namespace fs = std::filesystem;
using namespace bg2e::lib;
using db::detail::resourceDirectory;
using db::detail::validRelativeFile;

namespace {

using Links = std::map<fs::path, std::set<std::string>>;

void collectIds(const json::ArrayReader& nodes, std::set<std::string>& ids)
{
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const auto node = nodes.getObject(i);
        if (!node)
        {
            throw std::invalid_argument("Invalid scene node");
        }
        if (const auto components = node->getArray("components"))
        {
            for (size_t j = 0; j < components->size(); ++j)
            {
                const auto item = components->getObject(j);
                const auto type = item ? item->getString("type").value_or("") : "";
                if (type == "Drawable" || type == "DrawableInstance")
                {
                    const auto path = item->getString("path").value_or("");
                    if (LibraryResolver::isReference(path))
                    {
                        ids.insert(path.starts_with("@library/") ? path.substr(9) : "");
                    }
                }
            }
        }
        if (const auto children = node->getArray("children"))
        {
            collectIds(*children, ids);
        }
    }
}

Links sceneLinks(const fs::path& catalog, std::vector<std::string>& warnings, const fs::path& sceneRoot = {})
{
    Links links;
    const auto content = catalog.parent_path().parent_path();
    if (sceneRoot.empty() && catalog != content / "library" / "library.json")
    {
        return links;
    }
    const auto directory = sceneRoot.empty() ? content / "scene" : sceneRoot;
    std::error_code error;
    if (!fs::exists(directory, error) && !error)
    {
        return links;
    }
    fs::recursive_directory_iterator it(directory, error), end;
    for (; !error && it != end; it.increment(error))
    {
        const auto file = it->path();
        const auto status = it->symlink_status(error);
        if (error)
        {
            break;
        }
        if (db::detail::lowercaseExtension(file) != ".json" || !fs::is_regular_file(status))
        {
            continue;
        }
        try
        {
            const json::ObjectReader document(LibraryPrefab::readDocument(file));
            if (const auto nodes = document.getArray("scene"))
            {
                collectIds(*nodes, links[file]);
            }
        }
        catch (const std::exception& failure)
        {
            warnings.push_back(file.string() + ": " + failure.what());
        }
    }
    if (error)
    {
        warnings.push_back(directory.string() + ": " + error.message());
    }
    return links;
}

void prefabLinks(const NodeList& list, Links& links, std::vector<std::string>& warnings)
{
    for (size_t i = 0; i < list.size(); ++i)
    {
        const auto& node = list.at(i);
        if (const auto* group = dynamic_cast<const GroupNode*>(&node))
        {
            prefabLinks(group->children(), links, warnings);
        }
        else if (const auto* model = dynamic_cast<const ModelNode*>(&node))
        {
            const auto file = model->file().resolvedPath();
            if (db::detail::lowercaseExtension(file) == ".json" && !links.contains(file))
            {
                try
                {
                    auto dependencies = db::detail::prefabDependencies(file);
                    links.emplace(file, std::move(dependencies.ids));
                    for (const auto& type : dependencies.opaqueComponents)
                    {
                        warnings.push_back(file.string() + ": Unknown component dependencies: " + type);
                    }
                    for (const auto& message : dependencies.warnings)
                    {
                        warnings.push_back(file.string() + ": " + message);
                    }
                }
                catch (const std::exception& failure)
                {
                    warnings.push_back(file.string() + ": " + failure.what());
                }
            }
        }
    }
}

class ResourceReview {
  public:
    ResourceReview(const fs::path& directory, LibraryResourceAnalysis& analysis, const Library& library,
        fs::path sceneRoot = {})
        : _directory(directory), _analysis(analysis), _library(library), _sceneRoot(std::move(sceneRoot))
    {
    }

    void collect(const NodeList& list, const std::string& parent = "")
    {
        std::set<std::string> siblings;
        for (std::size_t index = 0; index < list.size(); ++index)
        {
            const auto& node = list.at(index);
            const auto id = parent + node.id();
            auto label = id;
            if (_analysis.sharedCatalog)
            {
                if (!node.id().empty() && !siblings.insert(node.id()).second)
                {
                    _analysis.warnings.push_back("Duplicate sibling ID in /" + parent + ": " + node.id());
                }
                try
                {
                    lib::detail::validateId(id);
                    if (node.id().find('/') != std::string::npos)
                    {
                        throw std::invalid_argument("Slash in ID segment");
                    }
                    if (node.type() != NodeType::Group && _library.hasUniqueIdPath(id))
                    {
                        _entries.insert(id);
                    }
                }
                catch (const std::invalid_argument&)
                {
                    label = parent + "[" + std::to_string(index) + " " + node.name() + "]";
                    _analysis.warnings.push_back("Empty or unusable ID at /" + label + ": " + node.id());
                }
            }
            add(node.icon().path());
            switch (node.type())
            {
            case NodeType::Group:
                collect(static_cast<const GroupNode&>(node).children(), label + "/");
                break;
            case NodeType::Model:
                addModel(static_cast<const ModelNode&>(node).file());
                break;
            case NodeType::Material:
                if (_analysis.sharedCatalog && !static_cast<const MaterialNode&>(node).hasMaterialModifier())
                {
                    warning(_analysis.libraryPath, "Missing material modifier at /" + label);
                }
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
        if (_analysis.sharedCatalog)
        {
            std::vector<std::string> warnings;
            const auto links = sceneLinks(_analysis.libraryPath, warnings, _sceneRoot);
            for (const auto& message : warnings)
            {
                incomplete(_analysis.libraryPath, message);
            }
            for (const auto& [file, ids] : links)
            {
                for (const auto& id : ids)
                {
                    follow(file, id);
                }
            }
            for (const auto& id : _entries)
            {
                if (!_called.contains(id))
                {
                    _analysis.entriesWithoutKnownCallers.push_back(id);
                }
            }
        }
        if (!_packageError.empty())
        {
            throw std::runtime_error("Invalid packaged library dependency: " + _packageError);
        }
        if (_analysis.cleanupBlocked)
        {
            _analysis.warnings.push_back("Dependency inspection is incomplete. Cleanup is disabled until dependencies can be verified.");
            scanFiles = false;
        }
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
        if (!_sceneRoot.empty() && _packageError.empty())
        {
            _packageError = _analysis.warnings.back();
        }
    }

    void incomplete(const fs::path& path, const std::string& message)
    {
        warning(path, message);
        _analysis.cleanupBlocked = _analysis.sharedCatalog || _analysis.cleanupBlocked;
    }

    void follow(const fs::path& file, const std::string& id)
    {
        try
        {
            lib::detail::validateId(id);
            const auto* node = _library.findByIdPath(id);
            const auto* model = dynamic_cast<const ModelNode*>(node);
            if (!model)
            {
                incomplete(file, (node ? "Expected a model at " : "Unknown ID ") + id);
                return;
            }
            _called.insert(id);
            if (!_library.hasUniqueIdPath(id))
            {
                _analysis.warnings.push_back(file.string() + ": Ambiguous link uses first complete match: " + id);
            }
            if (db::detail::lowercaseExtension(model->file().path()) != ".bg2")
            {
                incomplete(file, "Expected BG2 at " + id);
            }
            addModel(model->file());
        }
        catch (const std::exception& error)
        {
            incomplete(file, error.what());
        }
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
            incomplete(absolute, "Resource is outside the library resource directory");
        }
    }

    void addPortable(const fs::path& source)
    {
        std::string error;
        const auto file = db::resolvePrefabLoadPath(source, error);
        if (file.empty() || !lib::detail::insideDirectory(_directory, fs::canonical(file)))
        {
            incomplete(source, error.empty() ? "Portable prefab outside the library" : error);
            return;
        }

        // A portable directory is one managed resource. Protect all its files,
        // including opaque plugin assets, until its last catalog entry is gone.
        for (const auto& entry : fs::recursive_directory_iterator(file.parent_path()))
        {
            const auto status = entry.symlink_status();
            if (fs::is_regular_file(status))
            {
                add(entry.path());
            }
            else if (!fs::is_directory(status))
            {
                incomplete(entry.path(), "Invalid portable prefab entry");
            }
        }
        db::detail::PreparedPrefab prepared;
        if (!db::detail::preparePrefab(file, prepared, error, {}, {}, nullptr, db::detail::PrefabReadMode::Audit))
        {
            incomplete(file, error);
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
            if (source.empty())
            {
                incomplete(_directory / reference.path(), "Model unavailable for dependency inspection");
                return;
            }
            const auto canonical = fs::canonical(source);
            if (_active.contains(canonical))
            {
                incomplete(source, "Prefab reference cycle");
                return;
            }
            if (_active.size() >= 128)
            {
                incomplete(source, "Prefab reference depth exceeded");
                return;
            }
            if (!_models.insert(source).second)
            {
                return;
            }
            const auto extension = db::detail::lowercaseExtension(source);
            if (extension == ".bg2prefab")
            {
                addPortable(source);
                return;
            }
            if (extension == ".json")
            {
                const auto dependencies = db::detail::prefabDependencies(source);
                for (const auto& file : dependencies.files)
                {
                    add(file);
                }
                for (const auto& type : dependencies.opaqueComponents)
                {
                    if (_sceneRoot.empty() || !scene::ComponentFactoryRegistry::get().contains(type))
                    {
                        incomplete(source, "Unknown component dependencies: " + type);
                    }
                }
                for (const auto& message : dependencies.warnings)
                {
                    incomplete(source, message);
                }
                _active.insert(canonical);
                for (const auto& id : dependencies.ids)
                {
                    follow(source, id);
                }
                _active.erase(canonical);
                return;
            }
            if (_analysis.sharedCatalog && extension != ".bg2")
            {
                warning(source, "SDK insertion requires a BG2 model or prefab");
            }
            if (!db::detail::hasModelDependencyReader(extension))
            {
                incomplete(_directory / reference.path(), "Unsupported model dependency format");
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
                incomplete(model, message);
            }
        }
        catch (const std::exception& error)
        {
            incomplete(_directory / reference.path(), error.what());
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
                    const auto modified = fs::last_write_time(path, error);
                    if (error)
                    {
                        warning(path, error.message());
                        continue;
                    }
                    _analysis.unusedFiles.push_back({path.lexically_relative(_directory), bytes, modified});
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
    const Library& _library;
    fs::path _sceneRoot;
    std::string _packageError;
    std::set<fs::path> _active;
    std::set<std::string> _entries;
    std::set<std::string> _called;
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

LibraryResourceAnalysis analyzeCatalog(const fs::path& libraryPath, bool shared)
{
    LibraryResourceAnalysis result;
    result.sharedCatalog = shared;
    result.libraryPath = fs::absolute(libraryPath).lexically_normal();
    const auto loaded = [&]()
    {
        if (shared)
        {
            try
            {
                return LibrarySnapshot::open(result.libraryPath)->read();
            }
            catch (const std::exception& error)
            {
                // Keep best-effort diagnostics available for a damaged SDK catalog.
                result.cleanupBlocked = true;
                result.warnings.push_back(error.what());
            }
        }
        return loadLibrary(result.libraryPath);
    }();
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
    ResourceReview review(canonical, result, loaded.library);
    review.collect(loaded.library.root());
    review.finish(!symbolicRoot);
    return result;
}

}

std::vector<LibraryWarning> db::detail::changedBindings(const LibrarySnapshot& previous, const Library& edited)
{
    const auto before = previous.read();
    std::vector<LibraryWarning> result;
    std::vector<std::string> warnings;
    auto links = sceneLinks(previous.path(), warnings);
    prefabLinks(edited.root(), links, warnings);
    for (const auto& message : warnings)
    {
        result.push_back({{}, "path", "Could not check dependents: " + message});
    }
    for (const auto& [file, ids] : links)
    {
        for (const auto& id : ids)
        {
            const auto* old = dynamic_cast<const ModelNode*>(before.library.findByIdPath(id));
            const auto* current = dynamic_cast<const ModelNode*>(edited.findByIdPath(id));
            if (old && (!current || old->file().path() != current->file().path()))
            {
                result.push_back({old->uuid(), "path", file.string() + ": @library/" + id +
                    (current ? " now resolves to a different file" : " no longer resolves to a model")});
            }
        }
    }
    return result;
}

LibraryResourceAnalysis LibraryResourceManager::analyze(const fs::path& libraryPath)
{
    const auto active = LibraryResolver().snapshot();
    return analyzeCatalog(libraryPath, active && active->path() == fs::absolute(libraryPath).lexically_normal());
}

LibraryResourceAnalysis LibraryResourceManager::analyzeShared(const fs::path& libraryPath)
{
    return analyzeCatalog(libraryPath, true);
}

void LibraryResourceManager::verifyPackage(const fs::path& libraryPath, const fs::path& sceneRoot)
{
    if (!fs::is_directory(sceneRoot) || fs::is_symlink(sceneRoot))
    {
        throw std::runtime_error("Expected a physical packaged scene directory: " + sceneRoot.string());
    }
    const auto snapshot = LibrarySnapshot::open(libraryPath);
    const auto loaded = snapshot->read();
    for (const auto& warning : loaded.warnings)
    {
        if (warning.property != "id" && warning.property != "uuid")
        {
            throw std::runtime_error(snapshot->path().string() + ": " + warning.message);
        }
    }
    LibraryResourceAnalysis analysis;
    analysis.sharedCatalog = true;
    analysis.libraryPath = snapshot->path();
    ResourceReview review(fs::canonical(resourceDirectory(analysis.libraryPath)), analysis,
        loaded.library, fs::canonical(sceneRoot));
    review.collect(loaded.library.root());
    review.finish(false);
}

LibraryCleanupPlan LibraryResourceManager::createCleanupPlan(const LibraryResourceAnalysis& analysis,
    const std::vector<fs::path>& selectedFiles)
{
    if (analysis.cleanupBlocked)
    {
        throw std::runtime_error("Cannot clean up an incompletely inspected library");
    }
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
    const auto current = plan._analysis.sharedCatalog ? analyzeShared(plan._analysis.libraryPath) :
        analyze(plan._analysis.libraryPath);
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
            const auto reviewed = std::find_if(plan._analysis.unusedFiles.begin(), plan._analysis.unusedFiles.end(),
                [&](const auto& entry)
                {
                    return entry.path == file;
                });
            if (directoryError || reviewed == plan._analysis.unusedFiles.end() || !unused.contains(file) ||
                !fs::is_regular_file(fs::symlink_status(target)) ||
                fs::canonical(target) != target || fs::file_size(target) != reviewed->bytes ||
                fs::last_write_time(target) != reviewed->modified)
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
