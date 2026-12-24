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
#include <bg2e/db/file.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/utils/utils.hpp>

#include "../json/StrictJsonParser.hpp"
#include "PrefabPackage.hpp"
#include "PrefabImport.hpp"

#include <cmath>
#include <cstdint>
#include <fstream>
#include <optional>
#include <string_view>
#include <system_error>

namespace bg2e::db {
namespace {
namespace fs = std::filesystem;
using Document = std::shared_ptr<json::JsonNode>;
constexpr auto Extension = ".bg2prefab";

fs::file_status statusOf(const fs::path& path, std::string& error)
{
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    if (ec && ec != std::errc::no_such_file_or_directory)
    {
        error = "Cannot inspect " + path.string() + ": " + ec.message();
    }
    else if (fs::is_symlink(status))
    {
        error = "Symbolic links are not allowed for prefab destinations: " + path.string();
    }
    return status;
}

bool exactName(const fs::path& path, std::string& error)
{
    std::error_code ec;
    for (fs::directory_iterator it(path.parent_path(), ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->path().filename() == path.filename())
        {
            return true;
        }
    }
    error = ec ? "Cannot inspect " + path.string() + ": " + ec.message()
               : "Prefab name must match the exact spelling on disk: " + path.string();
    return false;
}

fs::path absoluteSelection(const fs::path& selection, std::string& error)
{
    error.clear();
    if (selection.empty() || selection.native().find(fs::path::value_type{}) != fs::path::string_type::npos)
    {
        error = "A prefab path is required";
        return {};
    }
    std::error_code ec;
    auto path = fs::absolute(selection, ec);
    if (ec)
    {
        error = "Cannot resolve " + selection.string() + ": " + ec.message();
        return {};
    }
    while (path.has_relative_path() && !path.has_filename())
    {
        path = path.parent_path();
    }
    if (!path.has_filename() || path.filename() == "." || path.filename() == "..")
    {
        error = "A named prefab directory or file is required: " + selection.string();
        return {};
    }
    // Resolve parent aliases before interpreting '..'. Never follow links
    // for the package directory or the document itself.
    auto parent = path.parent_path();
    while (parent.filename() == ".")
    {
        parent = parent.parent_path();
    }
    // Keep the selected package spelling intact on case-insensitive volumes.
    const bool namedFile = path.extension() == Extension && parent.filename() == path.stem();
    const auto container = namedFile ? parent.parent_path() : parent;
    const auto base = fs::weakly_canonical(container, ec);
    if (ec)
    {
        error = "Cannot resolve " + container.string() + ": " + ec.message();
        return {};
    }
    const auto directory = namedFile ? base / parent.filename() : base;
    if (!namedFile && path.extension() == Extension && directory.filename() == path.stem())
    {
        error = "Prefab directory must match the selected file exactly: " + path.string();
        return {};
    }
    const auto status = statusOf(directory, error);
    if (!error.empty())
    {
        return {};
    }
    if (fs::exists(status) && !fs::is_directory(status))
    {
        error = "Expected a directory: " + directory.string();
        return {};
    }
    return directory / path.filename();
}

fs::path documentPath(const fs::path& directory)
{
    auto file = directory.filename();
    file += Extension;
    return directory / file;
}

fs::path savePath(const fs::path& path, std::string& error)
{
    if (path.empty())
    {
        return {};
    }
    const auto name = path.extension() == Extension ? path.stem() : path.filename();
    if (name.empty() || name == "." || name == ".." || name == Extension || name.native().back() == '.')
    {
        error = "Invalid prefab name: " + path.string();
        return {};
    }
    auto directory = path.parent_path();
    if (directory.filename() != name)
    {
        directory /= name;
    }
    return documentPath(directory);
}

bool validEnvelope(const Document& document, std::string& error, bool importing = false)
{
    const json::ObjectReader root(document);
    const auto version = root.getObject("version");
    const auto nodes = root.getArray("scene");
    const auto node = nodes && nodes->size() == 1 ? nodes->getObject(0) : std::nullopt;
    if (root.getString("fileType") != "bg2e::prefab")
    {
        error = "Expected fileType bg2e::prefab";
    }
    else if (!version || version->getInteger<int>("major") != 1 ||
        version->getInteger<int>("minor") != 0 || version->getInteger<int>("rev") != 0)
    {
        error = "Expected prefab version 1.0.0";
    }
    else if (!root.getObject("drawables"))
    {
        error = "Expected a drawables object";
    }
    else if (!node || (!importing && node->getString("type") != "Node"))
    {
        error = "Expected exactly one Node in the scene array";
    }
    return error.empty();
}

void notify(const scene::SceneProgressCallback& progress, const char* phase, int completed)
{
    if (progress)
    {
        progress(phase, completed, 3);
    }
}

// StrictJsonParser checks escaped Unicode. Raw string bytes also have to
// represent Unicode scalar values in the shortest UTF-8 encoding.
bool validUtf8(std::string_view text)
{
    for (size_t i = 0; i < text.size(); ++i)
    {
        const auto lead = static_cast<unsigned char>(text[i]);
        if (lead < 0x80)
        {
            continue;
        }
        if (lead < 0xc2 || lead > 0xf4)
        {
            return false;
        }
        const unsigned count = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        uint32_t scalar = lead & (0x3f >> count);
        for (unsigned j = 0; j < count; ++j)
        {
            if (++i == text.size() || (text[i] & 0xc0) != 0x80)
            {
                return false;
            }
            scalar = (scalar << 6) | (text[i] & 0x3f);
        }
        if ((count == 2 && scalar < 0x800) || (count == 3 && scalar < 0x10000) ||
            (scalar >= 0xd800 && scalar <= 0xdfff) || scalar > 0x10ffff)
        {
            return false;
        }
    }
    return true;
}

Document readFile(const fs::path& path, std::string& error, const scene::SceneProgressCallback& progress, bool importing = false)
{
    notify(progress, "Read prefab", 0);
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = input.tellg();
    if (size <= 0 || static_cast<uintmax_t>(size) > std::string{}.max_size())
    {
        error = "Cannot read empty, inaccessible or oversized prefab: " + path.string();
        return {};
    }
    std::string text(static_cast<size_t>(size), '\0');
    input.seekg(0);
    if (!input.read(text.data(), size))
    {
        error = "Cannot read prefab: " + path.string();
        return {};
    }
    notify(progress, "Parse prefab", 1);
    if (!validUtf8(text))
    {
        error = "Invalid UTF-8 in " + path.string();
        return {};
    }
    json::detail::StrictJsonParser parser(text);
    auto document = parser.parse();
    if (parser.hasDuplicateKeys())
    {
        error = "Duplicate JSON key in " + path.string();
        return {};
    }
    notify(progress, "Validate prefab", 2);
    if (!validEnvelope(document, error, importing))
    {
        error += " in " + path.string();
        return {};
    }
    notify(progress, "Prefab document ready", 3);
    return document;
}

}

std::filesystem::path resolvePrefabLoadPath(const fs::path& selection, std::string& error)
{
    auto path = absoluteSelection(selection, error);
    if (path.empty())
    {
        return {};
    }
    auto status = statusOf(path, error);
    if (!error.empty())
    {
        return {};
    }
    if (fs::is_directory(status))
    {
        path = documentPath(path);
        status = statusOf(path, error);
    }
    if (!error.empty())
    {
        return {};
    }
    if (path != documentPath(path.parent_path()) || !fs::is_regular_file(status))
    {
        error = "Expected an existing Name/Name.bg2prefab document: " + path.string();
        return {};
    }
    if (!exactName(path.parent_path(), error) || !exactName(path, error))
    {
        return {};
    }
    return path;
}

std::filesystem::path resolvePrefabSavePath(const fs::path& selection, std::string& error)
{
    return savePath(absoluteSelection(selection, error), error);
}

PrefabSaveTarget inspectPrefabSaveTarget(const fs::path& selection, std::string& error)
{
    PrefabSaveTarget target;
    const auto selected = absoluteSelection(selection, error);
    target.path = savePath(selected, error);
    if (target.path.empty())
    {
        return target;
    }
    target.pathChanged = target.path != selected;
    const auto directory = target.path.parent_path();
    const auto folder = statusOf(directory, error);
    if (!error.empty())
    {
        return target;
    }
    if (!fs::exists(folder))
    {
        target.destination = PrefabDestination::NewDirectory;
        return target;
    }
    if (!fs::is_directory(folder))
    {
        error = "Prefab directory conflicts with a file: " + directory.string();
        return target;
    }
    if (!exactName(directory, error))
    {
        return target;
    }
    const auto file = statusOf(target.path, error);
    if (!error.empty())
    {
        return target;
    }
    if (!fs::exists(file))
    {
        std::error_code ec;
        const bool empty = fs::is_empty(directory, ec);
        if (ec)
        {
            error = "Cannot inspect " + directory.string() + ": " + ec.message();
            return target;
        }
        if (empty)
        {
            target.destination = PrefabDestination::EmptyDirectory;
            return target;
        }
        target.destination = PrefabDestination::UnrelatedContent;
        error = "Refusing to replace a non-prefab directory: " + directory.string();
        return target;
    }
    if (!fs::is_regular_file(file))
    {
        error = "Expected a regular prefab document: " + target.path.string();
        return target;
    }
    if (exactName(target.path, error))
    {
        target.destination = readPrefabDocument(target.path, error)
            ? PrefabDestination::ExistingPrefab : PrefabDestination::UnrelatedContent;
    }
    return target;
}

Document detail::readPrefabForImport(const fs::path& path, std::string& error)
{
    return readFile(path, error, {}, true);
}

Document readPrefabDocument(const fs::path& selection, std::string& error, scene::SceneProgressCallback progress)
{
    const auto path = resolvePrefabLoadPath(selection, error);
    if (path.empty())
    {
        return {};
    }
    try
    {
        return readFile(path, error, progress);
    }
    catch (const std::exception& failure)
    {
        error = "Cannot read prefab " + path.string() + ": " + failure.what();
        return {};
    }
}

namespace {

// Guard the engine serializer against null pointers, cycles, excessive nesting
// and non-finite numbers. JSON null itself is a valid JsonNode.
bool serializable(const Document& node, unsigned depth)
{
    if (!node || depth > 128)
    {
        return false;
    }
    if (node->isObject())
    {
        for (const auto& entry : node->objectValue())
        {
            if (!serializable(entry.second, depth + 1))
            {
                return false;
            }
        }
    }
    else if (node->isList())
    {
        for (const auto& child : node->listValue())
        {
            if (!serializable(child, depth + 1))
            {
                return false;
            }
        }
    }
    return !node->isNumber() || std::isfinite(node->numberValue());
}

struct DocumentStage {
    fs::path directory;
    fs::path file;

    ~DocumentStage()
    {
        std::error_code ignored;
        fs::remove(file, ignored);
        fs::remove(directory, ignored);
    }
};

}

bool detail::writeStagedPrefab(const Document& document, const fs::path& path, std::string& error)
{
    if (!validEnvelope(document, error) || !serializable(document, 0))
    {
        if (error.empty())
        {
            error = "Invalid prefab JSON tree";
        }
        return false;
    }
    {
        std::ofstream output(path, std::ios::binary);
        output << document->serialize();
        output.close();
        if (!output)
        {
            error = "Cannot write staged prefab: " + path.string();
            return false;
        }
    }
    return bool(readPrefabDocument(path, error));
}

bool writePrefabDocument(const Document& document, const fs::path& selection,
    std::string& error, scene::SceneProgressCallback progress)
{
    error.clear();
    try
    {
        notify(progress, "Validate prefab", 0);
        if (!validEnvelope(document, error))
        {
            error += " for " + selection.string();
            return false;
        }
        if (!serializable(document, 0))
        {
            error = "Invalid JSON tree for " + selection.string();
            return false;
        }
        notify(progress, "Serialize prefab", 1);
        const auto text = document->serialize();
        if (!validUtf8(text))
        {
            error = "Invalid UTF-8 for " + selection.string();
            return false;
        }
        notify(progress, "Write prefab", 2);
        const auto target = inspectPrefabSaveTarget(selection, error);
        if (!error.empty())
        {
            return false;
        }
        const auto parent = target.path.parent_path();
        std::error_code ec;
        if (target.destination == PrefabDestination::NewDirectory && !fs::create_directories(parent, ec))
        {
            error = "Cannot create prefab directory " + parent.string() +
                (ec ? ": " + ec.message() : " (destination changed)");
            return false;
        }
        const auto directory = parent / (".bg2e-document-" + utils::uniqueId());
        if (!fs::create_directory(directory, ec))
        {
            error = "Cannot stage prefab document in " + directory.string() +
                (ec ? ": " + ec.message() : " (name conflict)");
            return false;
        }
        DocumentStage stage{directory, directory / target.path.filename()};
        std::ofstream output(stage.file, std::ios::binary);
        output.write(text.data(), static_cast<std::streamsize>(text.size()));
        output.close();
        if (!output)
        {
            error = "Cannot write prefab document: " + stage.file.string();
            return false;
        }
        publishFile(stage.file, target.path, target.destination == PrefabDestination::ExistingPrefab);
    }
    catch (const std::exception& failure)
    {
        error = "Cannot write prefab " + selection.string() + ": " + failure.what();
        return false;
    }
    // A reporting failure cannot undo an already published document.
    try
    {
        notify(progress, "Prefab document saved", 3);
    }
    catch (const std::exception& failure)
    {
        error = "Prefab saved but the progress callback failed: " + std::string(failure.what());
    }
    return true;
}

}
