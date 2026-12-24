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

#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/json/JsonParser.hpp>
#include <bg2e/json/NodeReader.hpp>

#include "LibraryStorage.hpp"
#include "ModelDependencies.hpp"
#include "../lib/LibraryCodec.hpp"
#include "../lib/LibraryPaths.hpp"

#include <fstream>
#include <stdexcept>
#include <utility>

namespace bg2e::db {
namespace {
namespace fs = std::filesystem;
constexpr std::string_view prefix = "@library/";

std::shared_ptr<const LibrarySnapshot> activeSnapshot()
{
    const auto* loop = app::MainLoop::current();
    return loop ? loop->librarySnapshot() : nullptr;
}

bool inside(const fs::path& root, const fs::path& path)
{
    std::error_code error;
    const auto directory = fs::weakly_canonical(root, error);
    return !error && !directory.empty() && lib::detail::insideDirectory(directory, path);
}

bool projectDocument(const fs::path& document, const fs::path& catalog)
{
    const auto* loop = app::MainLoop::current();
    if (!loop || document.empty())
    {
        return false;
    }
    std::error_code error;
    const auto path = fs::weakly_canonical(fs::absolute(document), error);
    if (error)
    {
        return false;
    }
    if (inside(detail::resourceDirectory(catalog), path))
    {
        return true;
    }
    const auto root = catalog.parent_path().parent_path();
    if (loop->mode() == app::ApplicationMode::PackagedPlayer)
    {
#if defined(BG2E_IS_MAC)
        return inside(root.parent_path() / "scene", path);
#elif defined(BG2E_IS_LINUX)
        return inside(root / "scene", path) ||
            (root.filename() == "bin" && inside(root.parent_path() / "scene", path));
#else
        return inside(root / "scene", path);
#endif
    }
    if (inside(root / "scene", path))
    {
        return true;
    }

    // StageScene rebases custom search paths relative to the development deployment.
    auto deployment = base::PlatformTools::applicationPath();
#ifdef BG2E_IS_MAC
    deployment = deployment.parent_path();
#endif
    std::ifstream input(deployment / "scene-config.json");
    if (!input)
    {
        return false;
    }
    try
    {
        const json::ObjectReader config(json::JsonParser(&input).parse());
        const auto search = config.getString("searchPath").value_or("");
        const fs::path relative(std::u8string(search.begin(), search.end()));
        return !search.empty() && !relative.has_root_path() &&
            search.find_first_of("\\:") == std::string::npos && search.find('\0') == std::string::npos &&
            inside(deployment / relative, path);
    }
    catch (const std::exception&)
    {
        return false;
    }
}

}

LibraryResolver::LibraryResolver() : LibraryResolver(activeSnapshot())
{
}

LibraryResolver::LibraryResolver(std::shared_ptr<const LibrarySnapshot> source, fs::path document)
    : _source(std::move(source)), _document(std::move(document))
{
}

LibraryResolver LibraryResolver::forDocument(const fs::path& document)
{
    auto source = activeSnapshot();
    if (source && !projectDocument(document, source->path()))
    {
        source.reset();
    }
    return LibraryResolver(std::move(source), document);
}

bool LibraryResolver::isReference(std::string_view value) noexcept
{
    return value == "@library" || value.starts_with(prefix) || value.starts_with("@library\\");
}

const lib::Node& LibraryResolver::node(std::string_view idPath) const &
{
    lib::detail::validateId(idPath);
    if (!_source)
    {
        throw std::runtime_error("No known source catalog for " + std::string(idPath) +
            ". Supply the document's original LibrarySnapshot explicitly.");
    }
    if (!_catalog)
    {
        _catalog.emplace(_source->read());
    }
    const auto* found = _catalog->library.findByIdPath(idPath);
    if (!found)
    {
        throw std::runtime_error("Unknown library ID " + std::string(idPath) + " in " + _source->path().string());
    }
    return *found;
}

fs::path LibraryResolver::file(std::string_view idPath, std::string_view extension) const
{
    const auto* model = dynamic_cast<const lib::ModelNode*>(&node(idPath));
    if (!model)
    {
        throw std::invalid_argument("Expected a model node at " + std::string(idPath));
    }
    const auto path = model->file().resolvedPath();
    if (path.empty())
    {
        throw std::runtime_error("Broken library file for " + std::string(idPath) + ": " + model->file().path().string());
    }
    const auto actual = detail::lowercaseExtension(path);
    if (actual != extension && !(extension == ".json" && actual == ".bg2prefab"))
    {
        throw std::invalid_argument("Expected " + std::string(extension) + " at " + std::string(idPath) +
            ", found " + model->file().path().string());
    }
    return path;
}

fs::path LibraryResolver::modelFile(std::string_view idPath) const
{
    return file(idPath, ".bg2");
}

fs::path LibraryResolver::prefabFile(std::string_view idPath) const
{
    return file(idPath, ".json");
}

utils::MaterialModifier LibraryResolver::materialModifier(std::string_view idPath) const
{
    const auto* material = dynamic_cast<const lib::MaterialNode*>(&node(idPath));
    if (!material || !material->hasMaterialModifier())
    {
        throw std::invalid_argument("Expected a material modifier at " + std::string(idPath));
    }
    for (const auto& [key, texture] : lib::detail::LibraryCodec::textures(*material))
    {
        if (texture.status() == lib::ResourceStatus::Broken)
        {
            throw std::runtime_error("Broken " + std::string(idPath) + ".materialModifier." + key +
                ": " + texture.path().string());
        }
    }
    return material->materialModifier();
}

fs::path LibraryResolver::resolveModel(std::string_view value, const fs::path& base,
    std::string_view nodeName, std::string_view component) const
{
    if (!isReference(value))
    {
        return fs::absolute(base / fs::path(value)).lexically_normal();
    }
    try
    {
        if (!value.starts_with(prefix))
        {
            throw std::invalid_argument("Expected @library/ followed by a catalog ID path");
        }
        return modelFile(value.substr(prefix.size()));
    }
    catch (const std::exception& error)
    {
        throw std::runtime_error((_document.empty() ? base : _document).string() +
            " node '" + std::string(nodeName) + "' " + std::string(component) + ".path '" +
            std::string(value) + "': " + error.what());
    }
}

}
