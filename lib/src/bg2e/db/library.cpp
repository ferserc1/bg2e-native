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

#include <bg2e/db/library.hpp>
#include <bg2e/db/file.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/utils/utils.hpp>

#include "LibraryStorage.hpp"
#include "ModelDependencies.hpp"
#include "../json/StrictJsonParser.hpp"
#include "../lib/LibraryCodec.hpp"
#include "../lib/LibraryPaths.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <set>
#include <stdexcept>
#include <utility>

namespace bg2e::db {
namespace {

namespace fs = std::filesystem;
using namespace bg2e::lib;
using db::detail::resourceDirectory;
using lib::detail::LibraryCodec;

void warn(std::vector<LibraryWarning>& warnings, std::string uuid,
    std::string property, std::string message)
{
    std::clog << "Library warning: " << message << '\n';
    warnings.push_back({std::move(uuid), std::move(property), std::move(message)});
}

class IdentityChecks {
  public:
    explicit IdentityChecks(std::vector<LibraryWarning>& warnings) : _warnings(warnings) {}

    void check(const NodeList& siblings)
    {
        std::set<std::string> ids;
        for (std::size_t index = 0; index < siblings.size(); ++index)
        {
            const auto& node = siblings.at(index);
            if (!_uuids.insert(node.uuid()).second)
            {
                warn(_warnings, node.uuid(), "uuid",
                    "Duplicate UUID " + node.uuid() + "; UUID lookup is ambiguous");
            }
            if (!ids.insert(node.id()).second)
            {
                warn(_warnings, node.uuid(), "id", node.id().empty()
                    ? "Sibling nodes have no ID"
                    : "Duplicate sibling ID " + node.id() + "; ID path lookup is ambiguous");
            }
            if (node.id().find('/') != std::string::npos)
            {
                warn(_warnings, node.uuid(), "id", "ID contains the path separator: " + node.id());
            }
            if (node.type() == NodeType::Group)
            {
                check(static_cast<const GroupNode&>(node).children());
            }
        }
    }

  private:
    std::vector<LibraryWarning>& _warnings;
    std::set<std::string> _uuids;
};

struct UnavailableModelDependency : std::runtime_error {
    using std::runtime_error::runtime_error;
};

} // namespace

namespace detail {

std::set<fs::path> modelFiles(const fs::path& model)
{
    try
    {
        auto files = detail::readModelFiles(model);
        files.insert(model);
        return files;
    }
    catch (const std::runtime_error& error)
    {
        throw UnavailableModelDependency(error.what());
    }
}

std::filesystem::path copyModelPackage(const fs::path& source, const std::set<fs::path>& files,
    const fs::path& target)
{
    auto common = source.parent_path();
    for (const auto& file : files)
    {
        if (!fs::is_regular_file(file))
        {
            throw UnavailableModelDependency("Missing model dependency: " + file.string());
        }
        while (!lib::detail::insideDirectory(common, file))
        {
            if (common == common.root_path())
            {
                throw UnavailableModelDependency("Model dependencies use different filesystem roots");
            }
            common = common.parent_path();
        }
    }
    for (const auto& file : files)
    {
        const auto copy = target / file.lexically_relative(common);
        fs::create_directories(copy.parent_path());
        fs::copy_file(file, copy);
    }
    const auto output = target / source.lexically_relative(common);
    for (const auto& dependency : modelFiles(output))
    {
        if (!lib::detail::insideDirectory(target, dependency) || !fs::is_regular_file(dependency))
        {
            throw UnavailableModelDependency("Model dependency could not be relocated: " + dependency.string());
        }
    }
    return output;
}

}

namespace {

class Package {
  public:
    explicit Package(const fs::path& file)
        : _directory(resourceDirectory(file))
    {
        if (fs::is_symlink(_directory))
        {
            throw std::runtime_error("Library resource directory is a symbolic link");
        }
        fs::create_directories(_directory);
        do
        {
            _stage = _directory / ("resources-" + utils::uniqueId());
        }
        while (!fs::create_directory(_stage));
    }

    ~Package()
    {
        if (!_published || !_copied)
        {
            std::error_code error;
            fs::remove_all(_stage, error);
        }
    }

    std::string put(const fs::path& source, bool model)
    {
        auto& existing = model ? _models : _files;
        if (const auto found = existing.find(source); found != existing.end())
        {
            return found->second;
        }
        const auto files = model ? db::detail::modelFiles(source) : std::set<fs::path>{source};
        bool local = true;
        const auto canonicalDirectory = fs::canonical(_directory);
        for (const auto& file : files)
        {
            if (!fs::is_regular_file(file))
            {
                throw UnavailableModelDependency("Missing model dependency: " + file.string());
            }
            local = local && lib::detail::insideDirectory(_directory, file) &&
                lib::detail::insideDirectory(canonicalDirectory, fs::canonical(file));
        }
        auto output = source;
        if (!local)
        {
            const auto target = _stage / std::to_string(_files.size() + _models.size());
            if (model)
            {
                try
                {
                    output = db::detail::copyModelPackage(source, files, target);
                }
                catch (const UnavailableModelDependency&)
                {
                    fs::remove_all(target);
                    throw;
                }
            }
            else
            {
                fs::create_directories(target);
                output = target / source.filename();
                fs::copy_file(source, output);
            }
            _copied = true;
        }
        auto relative = output.lexically_relative(_directory).generic_string();
        existing.emplace(source, relative);
        return relative;
    }

    void publish(const fs::path& file, const std::string& document)
    {
        const auto staged = _stage / "library.pending";
        std::ofstream output;
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output.open(staged, std::ios::binary);
        output << document << '\n';
        output.close();
        db::publishFile(staged, file, true);
        _published = true;
    }

  private:
    fs::path _directory;
    fs::path _stage;
    std::map<fs::path, std::string> _files;
    std::map<fs::path, std::string> _models;
    bool _published = false;
    bool _copied = false;
};

void checkMetadata(const std::shared_ptr<json::JsonNode>& node, unsigned depth)
{
    if (!node || depth > 128)
    {
        throw std::invalid_argument("Invalid library metadata tree");
    }
    if (node->isObject())
    {
        for (const auto& [key, value] : node->objectValue())
        {
            checkMetadata(value, depth + 1);
        }
    }
    else if (node->isList())
    {
        for (const auto& value : node->listValue())
        {
            checkMetadata(value, depth + 1);
        }
    }
}

void reportBroken(const ResourceReference& reference, const Node& node,
    const std::string& property, std::vector<LibraryWarning>& warnings)
{
    if (reference.status() == ResourceStatus::Broken)
    {
        warn(warnings, node.uuid(), property,
            "Broken " + property + " reference: " + reference.path().string());
    }
}

void readNodes(const json::ArrayReader& input, const std::filesystem::path& directory,
    NodeList& nodes, std::vector<LibraryWarning>& warnings)
{
    for (std::size_t index = 0; index < input.size(); ++index)
    {
        const json::ObjectReader reader(input.getNode(index));
        const auto type = reader.getString("type").value_or("");
        const auto uuid = reader.getString("uuid").value_or("");
        std::unique_ptr<Node> node;
        if (type == "group")
        {
            node = std::make_unique<GroupNode>();
        }
        else if (type == "model")
        {
            node = std::make_unique<ModelNode>();
        }
        else if (type == "material")
        {
            node = std::make_unique<MaterialNode>();
        }
        else
        {
            warn(warnings, uuid, "type", "Skipping library node with missing or unsupported type: " + type);
            continue;
        }

        if (!uuid.empty())
        {
            node->setUuid(uuid);
        }
        node->setId(reader.getString("id").value_or(""));
        node->setName(reader.getString("name").value_or(""));
        node->setHidden(reader.getBool("hidden").value_or(false));
        node->setMetadata(reader.getNode("metadata"));

        const auto icon = LibraryCodec::reference(directory, reader.getString("icon").value_or(""));
        reportBroken(icon, *node, "icon", warnings);
        node->setIcon(icon);

        switch (node->type())
        {
        case NodeType::Group:
            if (const auto children = reader.getArray("children"))
            {
                readNodes(*children, directory, static_cast<GroupNode&>(*node).children(), warnings);
            }
            break;
        case NodeType::Model: {
            const auto file = LibraryCodec::reference(directory, reader.getString("file").value_or(""));
            reportBroken(file, *node, "file", warnings);
            static_cast<ModelNode&>(*node).setFile(file);
            break;
        }
        case NodeType::Material: {
            auto& material = static_cast<MaterialNode&>(*node);
            LibraryCodec::assignMaterial(material,
                utils::MaterialModifier(reader.getNode("materialModifier")), directory);
            for (const auto& [key, texture] : LibraryCodec::textures(material))
            {
                reportBroken(texture, material, "materialModifier." + key, warnings);
            }
            break;
        }
        }
        nodes.append(std::move(node));
    }
}

std::string writeReference(const ResourceReference& reference, const Node& node,
    const std::string& property, const bool model, Package& package,
    std::vector<LibraryWarning>& warnings)
{
    const auto source = reference.resolvedPath();
    if (source.empty())
    {
        if (!reference.path().empty())
        {
            warn(warnings, node.uuid(), property,
                "Broken " + property + " reference: " + reference.path().string());
        }
        return {};
    }
    try
    {
        return package.put(source, model);
    }
    catch (const UnavailableModelDependency& error)
    {
        warn(warnings, node.uuid(), property, error.what());
        return {};
    }
}

json::JsonList writeNodes(const NodeList& nodes, Package& package,
    std::vector<LibraryWarning>& warnings, unsigned depth = 0)
{
    if (depth > 64)
    {
        throw std::invalid_argument("Library groups are nested too deeply");
    }
    json::JsonList result;
    for (std::size_t index = 0; index < nodes.size(); ++index)
    {
        const auto& node = nodes.at(index);
        json::JsonObject fields{{"uuid", json::JSON(node.uuid())}};
        if (!node.id().empty())
        {
            fields["id"] = json::JSON(node.id());
        }
        if (!node.name().empty())
        {
            fields["name"] = json::JSON(node.name());
        }
        if (node.hidden())
        {
            fields["hidden"] = json::JSON(true);
        }
        if (node.metadata())
        {
            checkMetadata(node.metadata(), 0);
            fields["metadata"] = node.metadata();
        }
        if (!node.icon().path().empty())
        {
            fields["icon"] = json::JSON(writeReference(node.icon(), node, "icon", false, package, warnings));
        }

        switch (node.type())
        {
        case NodeType::Group:
            fields["type"] = json::JSON("group");
            fields["children"] = json::JSON(writeNodes(static_cast<const GroupNode&>(node).children(),
                package, warnings, depth + 1));
            break;
        case NodeType::Model:
            fields["type"] = json::JSON("model");
            fields["file"] = json::JSON(writeReference(static_cast<const ModelNode&>(node).file(),
                node, "file", true, package, warnings));
            break;
        case NodeType::Material: {
            fields["type"] = json::JSON("material");
            const auto& material = static_cast<const MaterialNode&>(node);
            if (material.hasMaterialModifier())
            {
                auto properties = LibraryCodec::materialProperties(material);
                for (const auto& [key, reference] : LibraryCodec::textures(material))
                {
                    properties[key] = json::JSON(writeReference(reference, node,
                        "materialModifier." + key, false, package, warnings));
                }
                fields["materialModifier"] = json::JSON(std::move(properties));
            }
            break;
        }
        }
        result.push_back(json::JSON(std::move(fields)));
    }
    return result;
}

std::string readDocument(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open library: " + file.string());
    }
    input.exceptions(std::ios::badbit);
    std::ostringstream bytes;
    bytes << input.rdbuf();
    if (bytes.bad())
    {
        throw std::runtime_error("Cannot read library: " + file.string());
    }
    return bytes.str();
}

LibraryLoadResult parseLibrary(const fs::path& file, const std::string& text, bool sdk)
{
    const json::ObjectReader reader(json::detail::StrictJsonParser(text).parse());
    const auto root = reader.getArray("root");
    if (!root)
    {
        throw std::invalid_argument("Library document must have a root array");
    }
    if (sdk && (reader.getString("fileType") != "vwgl::library" || reader.getString("version") != "1.2"))
    {
        throw std::invalid_argument("Expected a version 1.2 vwgl::library catalog");
    }
    LibraryLoadResult result;
    if (const auto marker = reader.getString("fileType"); marker && *marker != "vwgl::library")
    {
        warn(result.warnings, {}, "fileType", "Unrecognized library format marker: " + *marker);
    }
    const auto version = reader.getString("version").value_or("1.2");
    if (version != "1.1" && version != "1.2")
    {
        warn(result.warnings, {}, "version", "Attempting to load library version " + version);
    }
    readNodes(*root, resourceDirectory(file), result.library.root(), result.warnings);
    if (sdk)
    {
        for (const auto& warning : result.warnings)
        {
            if (warning.property == "type")
            {
                throw std::invalid_argument(warning.message);
            }
        }
    }
    IdentityChecks(result.warnings).check(result.library.root());
    return result;
}

}

LibraryLoadResult loadLibrary(const fs::path& filename)
{
    const auto file = fs::absolute(filename).lexically_normal();
    return parseLibrary(file, readDocument(file), false);
}

LibrarySnapshot::LibrarySnapshot(fs::path file)
    : _path(std::move(file))
{
}

std::shared_ptr<const LibrarySnapshot> LibrarySnapshot::open(const fs::path& filename)
{
    const auto file = fs::absolute(filename).lexically_normal();
    try
    {
        const auto directory = resourceDirectory(file);
        if (!fs::is_regular_file(file) || fs::is_symlink(file) ||
            !fs::is_directory(directory) || fs::is_symlink(directory))
        {
            throw std::runtime_error("Expected a physical JSON file and resource directory " + directory.string());
        }
        auto snapshot = std::shared_ptr<LibrarySnapshot>(new LibrarySnapshot(file));
        snapshot->_catalog = parseLibrary(file, readDocument(file), true);
        return snapshot;
    }
    catch (const std::exception& error)
    {
        throw std::runtime_error("Cannot open SDK library " + file.string() + ": " + error.what() +
            ". Restore the catalog and its resource directory or rebuild the package.");
    }
}

LibraryLoadResult LibrarySnapshot::read() const
{
    LibraryLoadResult result;
    lib::detail::LibraryCodec::copyTree(_catalog.library.root(), result.library.root());
    result.warnings = _catalog.warnings;
    return result;
}

namespace {

LibrarySaveResult writeLibrary(const lib::Library& library, const fs::path& filename,
    lib::Library* persisted = nullptr, LibraryLoadResult* committed = nullptr,
    std::vector<LibraryWarning> editWarnings = {})
{
    const auto file = fs::absolute(filename).lexically_normal();
    if (resourceDirectory(file) == file)
    {
        throw std::invalid_argument("Library filename must have an extension");
    }
    LibrarySaveResult result;
    Package package(file);
    const auto root = writeNodes(library.root(), package, result.warnings);
    IdentityChecks(result.warnings).check(library.root());
    const auto document = json::JSON(json::JsonObject{
        {"fileType", json::JSON("vwgl::library")},
        {"version", json::JSON("1.2")},
        {"root", json::JSON(root)}
    })->serialize();
    // Reject invalid JSON (for example non-finite numbers in programmatic metadata).
    const auto parsed = json::detail::StrictJsonParser(document).parse();
    if (persisted)
    {
        std::vector<LibraryWarning> warnings;
        readNodes(*json::ObjectReader(parsed).getArray("root"),
            resourceDirectory(file), persisted->root(), warnings);
    }
    if (committed)
    {
        lib::detail::LibraryCodec::copyTree(persisted->root(), committed->library.root());
        committed->warnings = result.warnings;
    }
    for (auto& warning : editWarnings)
    {
        result.warnings.push_back(std::move(warning));
    }
    package.publish(file, document);
    return result;
}

}

LibrarySaveResult saveLibrary(const lib::Library& library, const fs::path& filename)
{
    return writeLibrary(library, filename);
}

namespace detail {

LibrarySaveResult saveEditedLibrary(lib::Library& library, const fs::path& file, LibraryLoadResult* committed,
    std::vector<LibraryWarning> warnings)
{
    lib::Library persisted;
    auto result = writeLibrary(library, file, &persisted, committed, std::move(warnings));
    lib::detail::LibraryCodec::synchronize(library.root(), persisted.root());
    return result;
}

}

}
