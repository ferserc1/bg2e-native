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

#include "OpenLibrary.hpp"

#include <bg2e/utils/MaterialModifierDraft.hpp>
#include <bg2e/db/file.hpp>
#include <bg2e/utils/utils.hpp>

#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace bg2e_composer::command::library {
namespace {
using namespace bg2e;

void account(std::size_t& total, std::size_t bytes)
{
    if (bytes > std::numeric_limits<std::size_t>::max() - total)
    {
        throw std::length_error("Library history memory overflow");
    }
    total += bytes;
}

void accountValue(std::size_t& total, const json::JsonNode& value)
{
    account(total, sizeof(value) + 128);
    if (value.isString())
    {
        account(total, value.stringValue().capacity());
    }
    else if (value.isObject())
    {
        for (const auto& [key, child] : value.objectValue())
        {
            account(total, key.capacity() + 128);
            accountValue(total, *child);
        }
    }
    else if (value.isList())
    {
        account(total, value.listValue().capacity() * sizeof(json::JsonList::value_type));
        for (const auto& child : value.listValue())
        {
            accountValue(total, *child);
        }
    }
}

void accountReference(std::size_t& total, const lib::ResourceReference& reference)
{
    // Each loaded reference stores up to three paths: authored name, source,
    // and library directory. Charge the authored path and a buffer for the base.
    account(total, reference.path().native().capacity() * sizeof(std::filesystem::path::value_type) * 2);
    account(total, 1024);
}

void accountNodes(std::size_t& total, const lib::NodeList& list)
{
    for (std::size_t index = 0; index < list.size(); ++index)
    {
        const auto& node = list.at(index);
        account(total, 512 + node.uuid().capacity() + node.id().capacity() + node.name().capacity());
        accountReference(total, node.icon());
        if (node.metadata())
        {
            accountValue(total, *node.metadata());
        }
        if (const auto* group = dynamic_cast<const lib::GroupNode*>(&node))
        {
            accountNodes(total, group->children());
        }
        else if (const auto* model = dynamic_cast<const lib::ModelNode*>(&node))
        {
            accountReference(total, model->file());
        }
        else if (const auto* material = dynamic_cast<const lib::MaterialNode*>(&node))
        {
            if (material->hasMaterialModifier())
            {
                account(total, 16384);
            }
            for (const auto& field : utils::MaterialModifierDraft::fields())
            {
                if (const auto* texture = material->textureReference(field.name))
                {
                    accountReference(total, *texture);
                }
            }
        }
    }
}

namespace fs = std::filesystem;

void createDefaultLibrary(const fs::path& file)
{
    fs::create_directories(file.parent_path());
    if (fs::symlink_status(file).type() != fs::file_type::not_found)
    {
        return;
    }
    struct Staging {
        fs::path directory;
        ~Staging()
        {
            if (!directory.empty())
            {
                std::error_code error;
                fs::remove_all(directory, error);
            }
        }
    } staging;
    auto directory = file.parent_path() / (".library-" + bg2e::utils::uniqueId());
    while (!fs::create_directory(directory))
    {
        directory = file.parent_path() / (".library-" + bg2e::utils::uniqueId());
    }
    staging.directory = std::move(directory);
    const auto candidate = staging.directory / file.filename();
    db::saveLibrary(lib::Library{}, candidate);
    fs::create_directories(file.parent_path() / file.stem());
    try
    {
        db::publishFile(candidate, file);
    }
    catch (const std::system_error&)
    {
        if (!fs::is_regular_file(file))
        {
            throw;
        }
    }
}

}

void LibraryBrowserState::initializeDefault(const fs::path& path)
{
    if (_default)
    {
        return;
    }
    createDefaultLibrary(path);
    auto catalog = load(path);
    fs::create_directories(path.parent_path() / path.stem());
    _default = std::move(catalog);
    if (!_catalog)
    {
        show(_default, nullptr);
    }
}

std::shared_ptr<db::LibraryEditSession> LibraryBrowserState::session() const
{
    return _catalog ? _catalog->session : nullptr;
}

bool LibraryBrowserState::hasAlternateLibrary() const
{
    return _catalog && _catalog != _default;
}

std::shared_ptr<const LibraryBrowserState::Catalog> LibraryBrowserState::load(const fs::path& path)
{
    // Reuse live edit sessions held by the browser or a history entry.
    std::erase_if(_catalogs, [](const auto& entry)
    {
        return entry.second.expired();
    });
    const auto key = fs::canonical(path);
    if (const auto found = _catalogs.find(key); found != _catalogs.end())
    {
        if (auto retained = found->second.lock())
        {
            return retained;
        }
    }
    auto retained = std::make_shared<Catalog>();
    retained->session = std::make_shared<db::LibraryEditSession>(path);
    retained->retainedBytes = sizeof(Catalog) + sizeof(db::LibraryEditSession);
    accountNodes(retained->retainedBytes, retained->session->library().root());
    _catalogs[key] = retained;
    return retained;
}

void LibraryBrowserState::show(const std::shared_ptr<const Catalog>& catalog, const lib::GroupNode* group)
{
    const auto active = catalog ? catalog->session : nullptr;
    if (active)
    {
        _browser.setLibrary(std::shared_ptr<const lib::Library>(active, &active->library()), active->path());
    }
    else
    {
        _browser.setLibrary(nullptr);
    }
    if (!_browser.setCurrentGroup(group))
    {
        _browser.setCurrentGroup(nullptr);
    }
    _catalog = catalog;
}

OpenLibrary::OpenLibrary(const std::shared_ptr<LibraryBrowserState>& state, const fs::path& path)
    : _state(state)
{
    if (!state)
    {
        throw std::invalid_argument("Open Library requires a browser");
    }
    _before.catalog = state->_catalog;
    _after.catalog = path.empty() ? state->_default : state->load(path);
}

const app::CommandInfo& OpenLibrary::info() const noexcept
{
    return _info;
}

app::CommandMemory OpenLibrary::memory() const
{
    app::CommandMemory memory{sizeof(*this)};
    for (const auto& view : {&_before, &_after})
    {
        if (view->catalog)
        {
            memory.resources.push_back({view->catalog, view->catalog->retainedBytes});
        }
    }
    return memory;
}

app::CommandResult OpenLibrary::exchange(View& from, const View& to) noexcept
{
    auto state = _state.lock();
    if (!state || state->_catalog != from.catalog)
    {
        return {app::CommandStatus::Rejected, "The library browser was replaced"};
    }
    try
    {
        if (from.catalog == to.catalog)
        {
            return {app::CommandStatus::NoOp, {}};
        }
        const auto* current = state->_browser.currentGroup();
        from.group = current && from.catalog ? from.catalog->session->handle(*current) : lib::NodeHandle{};
        state->show(to.catalog, static_cast<const lib::GroupNode*>(to.group.get()));
        return {app::CommandStatus::Applied, {}};
    }
    catch (...)
    {
        return {app::CommandStatus::Failed, "Could not restore the library browser location"};
    }
}

app::CommandResult OpenLibrary::execute() noexcept
{
    return exchange(_before, _after);
}

app::CommandResult OpenLibrary::undo() noexcept
{
    return exchange(_after, _before);
}

app::CommandResult OpenLibrary::redo() noexcept
{
    return execute();
}

}
