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

#include <bg2e/db/LibraryEditSession.hpp>
#include <bg2e/db/file.hpp>
#include <bg2e/db/image.hpp>
#include <bg2e/utils/utils.hpp>

#include "ImportStage.hpp"
#include "SharedImport.hpp"
#include "LibraryStorage.hpp"
#include "ModelDependencies.hpp"
#include "../lib/DetachedNodes.hpp"
#include "../lib/LibraryCodec.hpp"
#include "../lib/LibraryPaths.hpp"
#include "../lib/StandaloneEditStrategy.hpp"

#include <exception>
#include <limits>
#include <stdexcept>
#include <utility>

namespace bg2e::db {
namespace fs = std::filesystem;
using namespace bg2e::lib;
using lib::detail::EditPolicy;
using db::detail::ImportStage;
using db::detail::copyModelPackage;
using db::detail::modelFiles;
using db::detail::resourceDirectory;
using db::detail::validRelativeFile;

namespace {

struct NodeLocation {
    NodeList* siblings;
    std::size_t index;
};

std::optional<NodeLocation> findNode(NodeList& list, const Node* target)
{
    if (!target)
    {
        return std::nullopt;
    }
    for (std::size_t index = 0; index < list.size(); ++index)
    {
        auto& node = list.at(index);
        if (&node == target)
        {
            return NodeLocation{&list, index};
        }
        if (auto* group = dynamic_cast<GroupNode*>(&node))
        {
            if (const auto found = findNode(group->children(), target))
            {
                return found;
            }
        }
    }
    return std::nullopt;
}

struct SiblingSelection {
    NodeList* list = nullptr;
    std::set<std::size_t> indices;
};

SiblingSelection selectSiblings(NodeList& root, const std::vector<NodeHandle>& selection)
{
    SiblingSelection result;
    for (const auto& handle : selection)
    {
        const auto location = findNode(root, handle.get());
        if (!location || (result.list && result.list != location->siblings))
        {
            throw std::invalid_argument("Library removal requires live sibling nodes in this catalog");
        }
        result.list = location->siblings;
        result.indices.insert(location->index);
    }
    return result;
}

bool isNonemptyGroup(const Node& node)
{
    const auto* group = dynamic_cast<const GroupNode*>(&node);
    return group && group->children().size() != 0;
}

void applyNodeEdit(Node& node, const LibraryNodeEdit& edit)
{
    if (edit.id)
    {
        node.setId(*edit.id);
    }
    if (edit.uuid)
    {
        node.setUuid(*edit.uuid);
    }
    if (edit.name)
    {
        node.setName(*edit.name);
    }
    if (edit.hidden)
    {
        node.setHidden(*edit.hidden);
    }
    if (edit.icon)
    {
        node.setIcon(*edit.icon);
    }
    if (edit.metadata)
    {
        node.setMetadata(*edit.metadata);
    }
}

std::unique_ptr<Node> copySubtree(const Node& source)
{
    auto copy = lib::detail::LibraryCodec::makeNode(source.type());
    const auto uuid = copy->uuid();
    lib::detail::LibraryCodec::copyValues(source, *copy);
    copy->setUuid(uuid);
    if (const auto* group = dynamic_cast<const GroupNode*>(&source))
    {
        auto& children = static_cast<GroupNode&>(*copy).children();
        for (std::size_t index = 0; index < group->children().size(); ++index)
        {
            children.append(copySubtree(group->children().at(index)));
        }
    }
    return copy;
}

}

LibraryEditSession::LibraryEditSession(const fs::path& libraryPath)
    : _policy(EditPolicy::Standalone), _path(fs::absolute(libraryPath).lexically_normal())
{
    auto loaded = loadLibrary(_path);
    _library = std::move(loaded.library);
    _loadWarnings = std::move(loaded.warnings);
}

LibraryEditSession::LibraryEditSession(std::shared_ptr<const LibrarySnapshot> snapshot)
    : _policy(EditPolicy::SharedCatalog), _snapshot(snapshot),
      _originals(std::make_shared<db::detail::OriginalRegistry>())
{
    if (!snapshot)
    {
        throw std::invalid_argument("SDK editing requires a catalog snapshot");
    }
    _path = snapshot->path();
    auto loaded = snapshot->read();
    _library = std::move(loaded.library);
    _loadWarnings = std::move(loaded.warnings);
}

std::shared_ptr<const LibrarySnapshot> LibraryEditSession::snapshot() const
{
#if defined(__cpp_lib_atomic_shared_ptr)
    return _snapshot.load();
#else
    return std::atomic_load(&_snapshot);
#endif
}

void LibraryEditSession::publishSnapshot(std::shared_ptr<const LibrarySnapshot> snapshot)
{
#if defined(__cpp_lib_atomic_shared_ptr)
    _snapshot.store(std::move(snapshot));
#else
    std::atomic_store(&_snapshot, std::move(snapshot));
#endif
}

LibrarySaveResult LibraryEditSession::persist(bool checkBindings)
{
    if (_policy == EditPolicy::Standalone)
    {
        return db::detail::saveEditedLibrary(_library, _path, nullptr);
    }
    // Allocate before publication. A failed save must leave the previous snapshot current.
    auto next = std::shared_ptr<LibrarySnapshot>(new LibrarySnapshot(_path));
    auto warnings = checkBindings ? db::detail::changedBindings(*snapshot(), _library) : std::vector<LibraryWarning>{};
    auto result = db::detail::saveEditedLibrary(_library, _path, &next->_catalog, std::move(warnings));
    publishSnapshot(std::move(next));
    return result;
}

NodeHandle LibraryEditSession::handle(const Node& node)
{
    const auto location = findNode(_library.root(), &node);
    if (!location)
    {
        throw std::invalid_argument("Node does not belong to this library");
    }
    return location->siblings->at(location->index).handle();
}

Node& LibraryEditSession::requireNode(const NodeHandle& target)
{
    const auto location = findNode(_library.root(), target.get());
    if (!location)
    {
        throw std::invalid_argument("Invalid library edit target");
    }
    return location->siblings->at(location->index);
}

NodeList& LibraryEditSession::children(const std::optional<NodeHandle>& parent)
{
    if (!parent)
    {
        return _library.root();
    }
    auto* group = dynamic_cast<GroupNode*>(&requireNode(*parent));
    if (!group)
    {
        throw std::invalid_argument("Library parent must be a group");
    }
    return group->children();
}

LibraryEditResult LibraryEditSession::append(NodeList& list, std::vector<std::unique_ptr<Node>> nodes)
{
    LibraryEditResult result;
    if (nodes.empty())
    {
        return result;
    }
    result.added.reserve(nodes.size());
    const auto previousSize = list.size();
    try
    {
        for (auto& node : nodes)
        {
            result.added.push_back(list.append(std::move(node)).handle());
        }
        result.warnings = persist().warnings;
    }
    catch (...)
    {
        while (list.size() > previousSize)
        {
            list.remove(list.size() - 1);
        }
        throw;
    }
    return result;
}

LibraryEditResult LibraryEditSession::createGroup(const std::optional<NodeHandle>& parent, const LibraryNodeEdit& edit)
{
    auto node = std::make_unique<GroupNode>();
    applyNodeEdit(*node, edit);
    std::vector<std::unique_ptr<Node>> nodes;
    nodes.push_back(std::move(node));
    return append(children(parent), std::move(nodes));
}

LibraryEditResult LibraryEditSession::createMaterial(const std::optional<NodeHandle>& parent,
    const LibraryNodeEdit& edit, const utils::MaterialModifier& modifier)
{
    auto node = std::make_unique<MaterialNode>();
    applyNodeEdit(*node, edit);
    node->setMaterialModifier(modifier);
    std::vector<std::unique_ptr<Node>> nodes;
    nodes.push_back(std::move(node));
    return append(children(parent), std::move(nodes));
}

LibraryEditResult LibraryEditSession::duplicateNode(const NodeHandle& target)
{
    const auto location = findNode(_library.root(), target.get());
    if (!location)
    {
        throw std::invalid_argument("Library duplication requires a live node in this catalog");
    }
    auto& siblings = *location->siblings;
    const auto& original = siblings.at(location->index);
    auto copy = copySubtree(original);
    copy->setName(original.name().empty() ? "Copy" : original.name() + " Copy");

    std::set<std::string> ids;
    for (std::size_t index = 0; index < siblings.size(); ++index)
    {
        ids.insert(siblings.at(index).id());
    }
    const auto baseId = original.id().empty() ? "copy" : original.id() + "-copy";
    auto id = baseId;
    for (std::size_t suffix = 2; ids.contains(id); ++suffix)
    {
        id = baseId + "-" + std::to_string(suffix);
    }
    copy->setId(std::move(id));

    LibraryEditResult result{{}, {copy->handle()}};
    const auto index = location->index + 1;
    siblings.insert(index, std::move(copy));
    try
    {
        result.warnings = persist().warnings;
    }
    catch (...)
    {
        siblings.remove(index);
        throw;
    }
    return result;
}

LibraryEditResult LibraryEditSession::commitEdit(Node& target, Node& replacement)
{
    lib::detail::LibraryCodec::swapValues(target, replacement);
    try
    {
        return {persist(target.id() != replacement.id()).warnings, {}};
    }
    catch (...)
    {
        lib::detail::LibraryCodec::swapValues(target, replacement);
        throw;
    }
}

LibraryEditResult LibraryEditSession::updateNode(const NodeHandle& target, const LibraryNodeEdit& edit)
{
    auto& node = requireNode(target);
    auto replacement = lib::detail::LibraryCodec::makeNode(node.type());
    lib::detail::LibraryCodec::copyValues(node, *replacement);
    applyNodeEdit(*replacement, edit);
    return commitEdit(node, *replacement);
}

LibraryEditResult LibraryEditSession::updateMaterial(const NodeHandle& target,
    const utils::MaterialModifier& modifier)
{
    auto* node = dynamic_cast<MaterialNode*>(&requireNode(target));
    if (!node)
    {
        throw std::invalid_argument("Library edit target must be a material");
    }
    MaterialNode replacement;
    lib::detail::LibraryCodec::copyValues(*node, replacement);
    replacement.setMaterialModifier(modifier);
    return commitEdit(*node, replacement);
}

LibraryRemovalReview LibraryEditSession::reviewRemoval(const std::vector<NodeHandle>& selection)
{
    const auto siblings = selectSiblings(_library.root(), selection);
    LibraryRemovalReview result;
    for (const auto index : siblings.indices)
    {
        auto& node = siblings.list->at(index);
        auto& group = isNonemptyGroup(node) ? result.nonemptyGroups : result.removable;
        group.push_back(node.handle());
    }
    return result;
}

LibraryEditResult LibraryEditSession::removeNodes(const std::vector<NodeHandle>& selection)
{
    const auto siblings = selectSiblings(_library.root(), selection);
    if (siblings.indices.empty())
    {
        return {};
    }
    for (const auto index : siblings.indices)
    {
        if (isNonemptyGroup(siblings.list->at(index)))
        {
            throw std::invalid_argument("Only empty library groups can be removed");
        }
    }
    lib::detail::DetachedNodes removed(*siblings.list, siblings.indices);
    auto result = persist(true);
    removed.commit();
    return {std::move(result.warnings), {}};
}

namespace {

using EditStrategy = lib::detail::StandaloneEditStrategy;

bool present(const fs::path& path)
{
    return fs::symlink_status(path).type() != fs::file_type::not_found;
}

}

LibraryEditResult LibraryEditSession::updateNodeIcon(const NodeHandle& target,
    std::span<const uint8_t> pixels, uint32_t width, uint32_t height)
{
    auto& node = requireNode(target);
    constexpr auto maxImageBytes = std::numeric_limits<int>::max();
    if (width == 0 || height == 0 || width > maxImageBytes / 4u ||
        height > maxImageBytes / (4u * width) ||
        pixels.size() != std::size_t(width) * height * 4)
    {
        throw std::invalid_argument("Invalid RGBA8 library icon dimensions or byte count");
    }

    if (node.uuid().find_first_of("/\\:*?\"<>|") != std::string::npos ||
        node.uuid().find('\0') != std::string::npos)
    {
        throw std::invalid_argument("The node UUID cannot be used in an icon filename");
    }

    const auto directory = resourceDirectory(_path);
    if (fs::is_symlink(directory))
    {
        throw std::runtime_error("Library resource directory is a symbolic link");
    }
    fs::create_directories(directory);
    const auto filename = "icon_" + node.uuid() + ".png";
    const auto file = directory / fs::path(std::u8string(filename.begin(), filename.end()));
    if (fs::is_symlink(file) || (fs::exists(file) && !fs::is_regular_file(file)))
    {
        throw std::runtime_error("The icon destination must be a regular file");
    }
    const auto stagingName = ".icon-" + utils::uniqueId();
    const auto staged = directory / (stagingName + ".png");
    const auto backup = directory / (stagingName + ".backup");
    const bool referenceChanged = node.icon().resolvedPath() != file;
    // A replacement icon can change the stored resource without changing the catalog JSON.
    std::shared_ptr<LibrarySnapshot> refreshed;
    if (!referenceChanged && _policy == EditPolicy::SharedCatalog)
    {
        refreshed.reset(new LibrarySnapshot(_path));
        refreshed->_catalog = snapshot()->read();
    }
    bool backedUp = false;
    bool published = false;

    try
    {
        saveImage(staged, pixels.data(), width, height, 4);
        if (referenceChanged && fs::exists(file))
        {
            fs::copy_file(file, backup);
            backedUp = true;
        }
        publishFile(staged, file, true);
        published = true;
        if (!referenceChanged)
        {
            if (refreshed)
            {
                publishSnapshot(std::move(refreshed));
            }
            return {};
        }
        LibraryNodeEdit edit;
        edit.icon = ResourceReference(file);
        auto result = updateNode(target, edit);
        std::error_code ignored;
        fs::remove(backup, ignored);
        return result;
    }
    catch (...)
    {
        std::error_code ignored;
        fs::remove(staged, ignored);
        if (published && backedUp)
        {
            try
            {
                publishFile(backup, file, true);
            }
            catch (...)
            {
                std::throw_with_nested(std::runtime_error(
                    "Could not restore the previous icon from " + backup.string()));
            }
        }
        else
        {
            fs::remove(backup, ignored);
            if (published)
            {
                fs::remove(file, ignored);
            }
        }
        throw;
    }
}

LibraryImportPlan LibraryEditSession::planImport(const std::vector<LibraryModelImport>& models) const
{
    if (_policy == EditPolicy::SharedCatalog)
    {
        std::vector<LibraryGeometryUse> uses;
        for (const auto& model : models)
        {
            uses.push_back({model.file, model.name});
        }
        return planShared(uses, false);
    }
    LibraryImportPlan result;
    result._libraryPath = _path;
    if (models.empty())
    {
        return result;
    }
    const auto directory = resourceDirectory(_path);
    const ImportStage probe(directory);
    std::vector<EditStrategy::Candidate> candidates;
    candidates.reserve(models.size());
    std::vector<std::size_t> reservations;
    for (const auto& model : models)
    {
        const auto source = fs::absolute(model.file).lexically_normal();
        if (db::detail::lowercaseExtension(source) != ".bg2" || !fs::is_regular_file(source))
        {
            throw std::invalid_argument("Library imports require an existing BG2 file: " + source.string());
        }
        const auto index = candidates.size();
        auto& candidate = candidates.emplace_back(EditStrategy::propose(source, model.name));
        candidate.destinationExists = present(directory / candidate.folder);
        // Creating empty reservations on the destination filesystem applies
        // its case and normalization rules to collisions within the batch.
        const auto staged = probe.path() / candidate.folder;
        if (fs::create_directory(staged))
        {
            reservations.push_back(index);
        }
        else
        {
            for (const auto previous : reservations)
            {
                if (fs::equivalent(staged, probe.path() / candidates[previous].folder))
                {
                    candidates[previous].sharedDestination = true;
                    break;
                }
            }
            candidate.sharedDestination = true;
        }
    }
    for (auto& candidate : candidates)
    {
        switch (EditStrategy::decide(candidate))
        {
        case EditStrategy::Decision::ReportCollision:
            result._collisions.push_back({std::move(candidate.source), std::move(candidate.folder)});
            break;
        case EditStrategy::Decision::CopyPackage:
            result._imports.push_back({std::move(candidate.source), std::move(candidate.name)});
            break;
        }
    }
    return result;
}

LibraryEditResult LibraryEditSession::importModels(const std::optional<NodeHandle>& parent,
    const LibraryImportPlan& plan)
{
    if (_policy == EditPolicy::SharedCatalog)
    {
        return publishShared(parent, plan, nullptr);
    }
    if (plan._shared || plan._libraryPath != _path)
    {
        throw std::invalid_argument("Import plan does not belong to this library");
    }
    auto& list = children(parent);
    if (plan._imports.empty())
    {
        return {};
    }
    const auto directory = resourceDirectory(_path);
    ImportStage package(directory);
    std::vector<std::unique_ptr<Node>> nodes;
    std::vector<fs::path> folders;
    for (const auto& model : plan._imports)
    {
        const auto folder = EditStrategy::modelFolder(model.name);
        if (present(directory / folder) || !fs::create_directory(package.path() / folder))
        {
            throw std::runtime_error("Library import destination already exists: " + folder.string());
        }
        auto staged = copyModelPackage(model.file, modelFiles(model.file), package.path() / folder);
        nodes.push_back(EditStrategy::makeModel(model.name, directory / staged.lexically_relative(package.path())));
        folders.push_back(folder);
    }
    package.publish(folders);
    auto result = append(list, std::move(nodes));
    package.keepPublished();
    return result;
}

LibraryEditResult LibraryEditSession::recoverModel(const std::optional<NodeHandle>& parent,
    const fs::path& relativeFile)
{
    if (!validRelativeFile(relativeFile) || db::detail::lowercaseExtension(relativeFile) != ".bg2")
    {
        throw std::invalid_argument("Recovery requires a relative BG2 resource path");
    }
    auto& list = children(parent);
    const auto directory = resourceDirectory(_path);
    if (fs::is_symlink(directory))
    {
        throw std::runtime_error("Library resource directory is a symbolic link");
    }
    const auto root = fs::canonical(directory);
    const auto file = (directory / relativeFile).lexically_normal();
    for (const auto& dependency : modelFiles(file))
    {
        if (!fs::is_regular_file(dependency) || !lib::detail::insideDirectory(directory, dependency) ||
            !lib::detail::insideDirectory(root, fs::canonical(dependency)))
        {
            throw std::runtime_error("Recovery requires existing local resources: " + dependency.string());
        }
    }
    std::vector<std::unique_ptr<Node>> nodes;
    nodes.push_back(EditStrategy::makeModel(file.stem().string(), file));
    return append(list, std::move(nodes));
}


}
