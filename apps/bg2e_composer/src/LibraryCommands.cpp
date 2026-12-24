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

#include "AppDelegate.hpp"
#include "command/library/OpenLibrary.hpp"

#include <bg2e/app/MainLoop.hpp>
#include <bg2e/db/LibraryEditSession.hpp>
#include <bg2e/db/LibraryResolver.hpp>

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <utility>

namespace bg2e_composer {

bool AppDelegate::sceneLibraryCommandsAvailable(bool includeLibraryWorkspace) const
{
    return document() && document()->root && document()->commands && !commandFaulted() &&
        !sceneLoading() && !_pendingIo && !_imports.busy() && !_importPublicationPending &&
        !volumeSessionActive() && ((includeLibraryWorkspace && _libraryWorkspaceActive) ||
            !_sceneShortcutScope || _sceneShortcutScope());
}

void AppDelegate::openLibrary(const std::shared_ptr<command::library::LibraryBrowserState>& browser,
    const std::filesystem::path& path)
{
    if (!command::library::LibraryBrowserState::canSwitch() || !browser ||
        !sceneLibraryCommandsAvailable(true) || !settleEditDrafts())
    {
        return;
    }
    try
    {
        auto action = std::make_unique<command::library::OpenLibrary>(browser, path);
        submitNodeCommand(document()->root, std::move(action), command::Boundary::CpuValue, {});
    }
    catch (const std::exception& error)
    {
        _status = error.what();
    }
}

void AppDelegate::insertLibraryModel(const bg2e::lib::ModelNode& node)
{
    if (!sceneLibraryCommandsAvailable())
    {
        return;
    }
    try
    {
        const auto path = node.file().resolvedPath();
        if (path.empty())
        {
            _status = "The library model has no available file";
            return;
        }
        ImportRequest request;
        request.documentGeneration = document()->generation;
        request.fileName = node.name().empty() ? path.stem().string() : node.name();
        request.filePath = path;
        request.fromLibrary = true;
        auto* loop = bg2e::app::MainLoop::current();
        auto extension = path.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c)
        {
            return static_cast<char>(std::tolower(c));
        });
        request.portablePrefab = extension == ".bg2prefab";
        if (loop && loop->libraryEditor())
        {
            if (extension != ".bg2" && extension != ".json" && !request.portablePrefab)
            {
                _status = "SDK insertion requires a BG2 model or prefab.";
                return;
            }
            const auto& library = loop->libraryEditor()->library();
            request.modelId = library.idPath(node);
            if (request.modelId.empty())
            {
                _status = "The selected ID path is missing or ambiguous.";
                return;
            }
            request.catalog = loop->librarySnapshot();
            const bg2e::db::LibraryResolver resolver(request.catalog);
            request.filePath = extension == ".bg2" ? resolver.modelFile(request.modelId) : resolver.prefabFile(request.modelId);
        }
        enqueueImport(std::move(request));
    }
    catch (const std::exception& error)
    {
        _status = error.what();
        if (!command::library::LibraryBrowserState::canSwitch())
        {
            _status += " See Window > Library Resources in the Library workspace.";
        }
    }
}

void AppDelegate::applyLibraryMaterial(const bg2e::lib::MaterialNode& node)
{
    if (!sceneLibraryCommandsAvailable() || !_selection || !settleEditDrafts())
    {
        return;
    }
    try
    {
        bg2e::ui::MaterialEditTargets targets;
        for (const auto& item : _selection->selectedItems())
        {
            targets.selection.push_back(*item);
        }
        if (targets.selection.empty())
        {
            _status = "Select one or more submeshes to apply a library material";
            return;
        }
        bg2e::ui::MaterialEditIntent intent;
        intent.patch = node.materialModifier();
        if (!intent.patch->isValid())
        {
            _status = "The library material has no modifier";
            return;
        }
        intent.ordinaryAo = intent.patch->changesTextureSource(static_cast<uint32_t>(bg2e::draw::TextureSlot::AmbientOcclusion));
        queueMaterialEdit(std::move(targets), std::move(intent), {}, "Apply Library Material");
    }
    catch (const std::exception& error)
    {
        _status = error.what();
    }
}

}
