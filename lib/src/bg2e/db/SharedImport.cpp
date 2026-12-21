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

#include "SharedImport.hpp"
#include "PrefabConversion.hpp"
#include "ImportStage.hpp"
#include "LibraryStorage.hpp"
#include "ModelDependencies.hpp"

#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/db/scene.hpp>

#include <array>
#include <fstream>
#include <stdexcept>

namespace bg2e::db {
namespace fs = std::filesystem;
using Strategy = lib::detail::SharedEditStrategy;

namespace detail {

struct FileStamp {
    fs::file_time_type modified;
    std::uintmax_t size;
    uint64_t checksum;
    bool operator==(const FileStamp&) const = default;
};

struct SharedImport {
    struct Original {
        Strategy::Identity identity;
        fs::path source;
        fs::path destination;
        std::string name;
        std::string idPath;
        fs::path folder;
        std::set<fs::path> files;
    };

    std::shared_ptr<const OriginalRegistry> session;
    std::shared_ptr<const LibrarySnapshot> catalog;
    bool prefab = false;
    std::vector<Original> originals;
    std::vector<std::size_t> order;
    std::vector<std::string> paths;
    std::vector<LibraryGeometryUse> uses;
    std::map<fs::path, FileStamp> inputs;
};

}

namespace {

using Plan = detail::SharedImport;

detail::FileStamp stamp(const fs::path& path)
{
    if (!fs::is_regular_file(path))
    {
        throw std::runtime_error("Missing import dependency: " + path.string());
    }
    const auto modified = fs::last_write_time(path);
    const auto size = fs::file_size(path);
    std::ifstream input(path, std::ios::binary);
    std::array<char, 65536> bytes;
    uint64_t checksum = 14695981039346656037ull;
    while (input.read(bytes.data(), bytes.size()) || input.gcount())
    {
        for (std::streamsize i = 0; i < input.gcount(); ++i)
        {
            checksum = (checksum ^ static_cast<unsigned char>(bytes[i])) * 1099511628211ull;
        }
    }
    if (!input.eof() || input.bad() || modified != fs::last_write_time(path) || size != fs::file_size(path))
    {
        throw std::runtime_error("Cannot read a stable import dependency: " + path.string());
    }
    return {modified, size, checksum};
}

void remember(Plan& plan, const std::set<fs::path>& files)
{
    for (const auto& file : files)
    {
        if (!plan.inputs.contains(file))
        {
            plan.inputs.emplace(file, stamp(file));
        }
    }
}

void checkRevision(const LibraryGeometryUse& use)
{
    if (!use.liveIdentity.empty() && (!use.currentRevision || use.currentRevision() != use.revision))
    {
        throw std::runtime_error("Stale live geometry: " + use.liveIdentity);
    }
}

bool equalFiles(const fs::path& left, const fs::path& right)
{
    if (fs::file_size(left) != fs::file_size(right))
    {
        return false;
    }
    std::ifstream a(left, std::ios::binary);
    std::ifstream b(right, std::ios::binary);
    std::array<char, 65536> x, y;
    do
    {
        a.read(x.data(), x.size());
        b.read(y.data(), y.size());
        if (a.gcount() != b.gcount() || !std::equal(x.begin(), x.begin() + a.gcount(), y.begin()))
        {
            return false;
        }
    }
    while (a && b);
    return a.eof() && b.eof() && !a.bad() && !b.bad();
}

// Only compare a known original with its copy. Match dependencies by their
// path relative to the BG2, including references in sibling directories.
bool matches(const Plan::Original& original, const fs::path& copy, const fs::path& directory)
{
    auto files = detail::modelFiles(copy);
    const auto root = fs::canonical(directory);
    for (const auto& file : original.files)
    {
        const auto target = file == original.source ? copy :
            (copy.parent_path() / file.lexically_relative(original.source.parent_path())).lexically_normal();
        if (!files.erase(target) || !fs::is_regular_file(target) ||
            !lib::detail::insideDirectory(root, fs::canonical(target)) ||
            (target != file && !equalFiles(file, target)))
        {
            return false;
        }
    }
    return files.empty();
}

void locateOriginal(Plan& plan, Plan::Original& original, const Strategy& strategy,
    const fs::path& directory, const std::string& destinationId)
{
    const auto entry = strategy.candidate(original.identity, destinationId, plan.session->files);
    if (entry)
    {
        const auto file = entry->model->file().resolvedPath();
        try
        {
            if (!file.empty() && detail::lowercaseExtension(file) == ".bg2" && matches(original, file, directory))
            {
                remember(plan, detail::modelFiles(file));
                original.destination = file;
                original.idPath = entry->idPath;
                return;
            }
        }
        catch (const std::runtime_error&)
        {
            if (file == original.source)
            {
                throw;
            }
            // An unavailable older copy cannot serve as a reuse candidate.
        }
        if (!destinationId.empty() || file == original.source)
        {
            throw std::invalid_argument("Catalog model changed or is incomplete: " + entry->idPath);
        }
    }
    original.folder = "model-" + utils::uniqueId();
    if (fs::symlink_status(directory / original.folder).type() != fs::file_type::not_found)
    {
        throw std::runtime_error("Shared model folder already exists: " + original.folder.string());
    }
}

// Append only after all staging and validation. Reverse order also removes
// generated children before removing their newly created parent.
class Additions {
  public:
    explicit Additions(std::size_t capacity)
    {
        _lists.reserve(capacity);
    }

    ~Additions()
    {
        while (!_lists.empty())
        {
            auto* list = _lists.back();
            list->remove(list->size() - 1);
            _lists.pop_back();
        }
    }

    lib::Node& append(lib::NodeList& list, std::unique_ptr<lib::Node> node)
    {
        auto& added = list.append(std::move(node));
        _lists.push_back(&list);
        return added;
    }

    void commit() noexcept { _lists.clear(); }

  private:
    std::vector<lib::NodeList*> _lists;
};

}

const std::vector<std::string>& LibraryImportPlan::modelIdPaths() const
{
    static const std::vector<std::string> empty;
    return _shared ? _shared->paths : empty;
}

LibraryImportPlan LibraryEditSession::planPrefab(const std::vector<LibraryGeometryUse>& uses) const
{
    return planShared(uses, true);
}

LibraryImportPlan LibraryEditSession::planShared(const std::vector<LibraryGeometryUse>& uses, bool prefab) const
{
    if (!_originals)
    {
        throw std::logic_error("Shared imports require an SDK library session");
    }
    auto plan = std::make_shared<Plan>();
    plan->session = _originals;
    plan->catalog = snapshot();
    plan->prefab = prefab;
    plan->uses = uses;
    remember(*plan, {_path});
    const auto directory = detail::resourceDirectory(_path);
    Strategy strategy(_library, directory);
    lib::Library empty;
    std::map<Strategy::Identity, std::size_t> positions;
    LibraryImportPlan result;
    result._libraryPath = _path;
    for (const auto& use : uses)
    {
        checkRevision(use);
        if (plan->catalog != snapshot())
        {
            throw std::runtime_error("Catalog changed during shared import planning");
        }
        auto file = use.file.empty() ? fs::path{} : fs::absolute(use.file).lexically_normal();
        std::string destinationId;
        if (!use.idPath.empty())
        {
            const auto resolved = LibraryResolver(use.sourceCatalog).modelFile(use.idPath);
            if (!file.empty() && file != resolved)
            {
                throw std::invalid_argument("Model file disagrees with source catalog: " + use.idPath);
            }
            file = resolved;
            if (use.sourceCatalog->path() == _path)
            {
                destinationId = use.idPath;
                if (strategy.requireLink(destinationId).model->file().resolvedPath() != file)
                {
                    throw std::invalid_argument("Source link no longer resolves to the same original");
                }
            }
        }
        if (detail::lowercaseExtension(file) != ".bg2" || !fs::is_regular_file(file))
        {
            throw std::invalid_argument("Expected an existing BG2 original: " + file.string());
        }
        const auto name = use.name.empty() ? file.stem().string() : use.name;
        const auto key = Strategy::identify(file, use.liveIdentity, use.revision);
        const auto [position, inserted] = positions.emplace(key, plan->originals.size());
        if (inserted)
        {
            auto& original = plan->originals.emplace_back();
            original.identity = key;
            original.source = file;
            original.name = name;
        }
        auto& original = plan->originals.at(position->second);
        // Prefer an authored destination link regardless of traversal order.
        if (!destinationId.empty())
        {
            if (!original.idPath.empty() && original.source != file)
            {
                throw std::invalid_argument("A live resource refers to conflicting catalog originals");
            }
            original.source = file;
            original.idPath = destinationId;
        }
        plan->order.push_back(position->second);
        if (prefab)
        {
            plan->paths.push_back(destinationId);
        }
        result._imports.push_back({file, name});
    }
    for (auto& original : plan->originals)
    {
        original.files = detail::modelFiles(original.source);
        remember(*plan, original.files);
        const auto requested = original.idPath;
        locateOriginal(*plan, original, strategy, directory, requested);
        if (prefab && original.idPath.empty())
        {
            const auto* group = strategy.generatedGroup();
            const auto& siblings = group ? group->children() : empty.root();
            original.idPath = "drawables/" + strategy.reserveId(siblings, original.name);
        }
    }
    for (std::size_t i = 0; i < plan->paths.size(); ++i)
    {
        if (plan->paths[i].empty())
        {
            plan->paths[i] = plan->originals[plan->order[i]].idPath;
        }
    }
    result._shared = std::move(plan);
    return result;
}

LibraryEditResult LibraryEditSession::importPrefab(const std::optional<lib::NodeHandle>& parent,
    const LibraryImportPlan& plan, const LibraryPrefabImport& prefab)
{
    return publishShared(parent, plan, &prefab);
}

LibraryEditResult LibraryEditSession::publishShared(const std::optional<lib::NodeHandle>& parent,
    const LibraryImportPlan& request, const LibraryPrefabImport* prefab)
{
    const auto plan = request._shared;
    if (!plan || !_originals || plan->session != _originals || plan->catalog != snapshot() ||
        plan->prefab != bool(prefab))
    {
        throw std::invalid_argument("Stale or incompatible shared library import plan");
    }
    if (prefab)
    {
        detail::validatePrefab(*prefab, plan->paths);
    }
    (void)children(parent);
    if (!prefab && plan->originals.empty())
    {
        return {};
    }
    const auto directory = detail::resourceDirectory(_path);
    detail::ImportStage stage(directory);
    std::vector<fs::path> folders;
    std::vector<fs::path> destinations;
    auto registry = _originals->files;
    for (const auto& original : plan->originals)
    {
        auto output = original.destination;
        if (!original.folder.empty())
        {
            const auto target = stage.path() / original.folder;
            if (!fs::create_directory(target))
            {
                throw std::runtime_error("Shared import folder collision");
            }
            const auto staged = detail::copyModelPackage(original.source, original.files, target);
            if (!matches(original, staged, target))
            {
                throw std::runtime_error("Staged package differs from source: " + original.source.string());
            }
            output = directory / staged.lexically_relative(stage.path());
            folders.push_back(original.folder);
        }
        registry[original.identity] = output;
        destinations.push_back(output);
    }

    fs::path document;
    std::map<fs::path, detail::FileStamp> sidecarInputs;
    if (prefab)
    {
        if (prefab->name.empty() || !prefab->document)
        {
            throw std::invalid_argument("Prefab import requires a name and a detached scene document");
        }
        const fs::path folder = "prefab-" + utils::uniqueId();
        const auto target = stage.path() / folder;
        if (!fs::create_directory(target))
        {
            throw std::runtime_error("Prefab import folder collision");
        }
        for (const auto& [relative, source] : prefab->sidecars)
        {
            if (!detail::validRelativeFile(relative) || relative.filename().empty() ||
                relative.generic_string().find_first_of("\\:") != std::string::npos ||
                relative.native().find(fs::path::value_type{}) != fs::path::string_type::npos)
            {
                throw std::invalid_argument("Unsafe prefab sidecar path: " + relative.string());
            }
            sidecarInputs.try_emplace(source, stamp(source));
            const auto file = target / relative;
            fs::create_directories(file.parent_path());
            fs::copy_file(source, file);
            if (!equalFiles(source, file))
            {
                throw std::runtime_error("Prefab sidecar changed during import: " + source.string());
            }
        }
        if (fs::exists(target / "scene.json"))
        {
            throw std::invalid_argument("A prefab sidecar occupies scene.json");
        }
        writeSceneDocument(prefab->document, target / "scene.json");
        document = directory / folder / "scene.json";
        folders.push_back(folder);
    }

    for (const auto& use : plan->uses)
    {
        checkRevision(use);
    }
    if (plan->catalog != snapshot())
    {
        throw std::runtime_error("Catalog changed before shared publication");
    }
    const auto verify = [](const auto& inputs)
    {
        for (const auto& [path, expected] : inputs)
        {
            if (stamp(path) != expected)
            {
                throw std::runtime_error("Shared import input changed: " + path.string());
            }
        }
    };
    verify(plan->inputs);
    verify(sidecarInputs);

    auto& visible = children(parent);
    Strategy strategy(_library, directory);
    LibraryEditResult result;
    Additions additions(plan->order.size() + 2);
    stage.publish(folders);
    if (prefab)
    {
        lib::NodeList* generated = nullptr;
        for (std::size_t i = 0; i < plan->originals.size(); ++i)
        {
            const auto& original = plan->originals[i];
            if (original.folder.empty())
            {
                continue;
            }
            if (!generated)
            {
                const auto* group = strategy.generatedGroup();
                auto& node = group ? requireNode(handle(*group)) : additions.append(_library.root(), Strategy::makeGroup());
                generated = &static_cast<lib::GroupNode&>(node).children();
            }
            auto model = strategy.makeModel(*generated, original.name, destinations[i], true);
            auto& inserted = additions.append(*generated, std::move(model));
            if (_library.findByIdPath(original.idPath) != &inserted)
            {
                throw std::runtime_error("Generated library ID collision: " + original.idPath);
            }
        }
        for (std::size_t i = 0; i < plan->paths.size(); ++i)
        {
            const auto* model = dynamic_cast<const lib::ModelNode*>(_library.findByIdPath(plan->paths[i]));
            if (!model || model->file().resolvedPath() != destinations[plan->order[i]])
            {
                throw std::runtime_error("Prefab link no longer resolves: " + plan->paths[i]);
            }
        }
        auto model = strategy.makeModel(visible, prefab->name, document, false);
        result.added.push_back(additions.append(visible, std::move(model)).handle());
    }
    else
    {
        for (std::size_t i = 0; i < plan->order.size(); ++i)
        {
            auto model = strategy.makeModel(visible, request._imports[i].name, destinations[plan->order[i]], false);
            result.added.push_back(additions.append(visible, std::move(model)).handle());
        }
    }
    result.warnings = persist().warnings;
    additions.commit();
    stage.keepPublished();
    _originals->files.swap(registry);
    return result;
}

}
