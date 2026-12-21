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

#include "LibraryWorkspace.hpp"
#include "../../AppDelegate.hpp"
#include "../../command/library/OpenLibrary.hpp"
#include "../common/WorkspaceSlots.hpp"

#include <bg2e/app/FileDialog.hpp>
#include <bg2e/db/LibraryPrefab.hpp>
#include <bg2e/draw/DrawableCache.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/ui/Group.hpp>
#include <bg2e/utils/utils.hpp>

#include <filesystem>
#include <stdexcept>
#include <utility>

namespace bg2e_composer::workspaces::library {
namespace {
namespace fs = std::filesystem;

struct ExportDirectory {
    ExportDirectory()
    {
        do
        {
            path = fs::temp_directory_path() / ("bg2e-library-export-" + bg2e::utils::uniqueId());
        }
        while (!fs::create_directory(path));
    }

    ~ExportDirectory()
    {
        std::error_code error;
        fs::remove_all(path, error);
    }

    fs::path path;
};

}

LibraryWorkspace::LibraryWorkspace(const std::shared_ptr<AppDelegate>& delegate,
    std::shared_ptr<command::library::LibraryBrowserState> state)
    : _delegate(delegate), _state(std::move(state))
{
    _editor.materialEditor().onGetMaterial([owner = _delegate]() -> std::optional<bg2e::base::MaterialAttributes>
    {
        const auto active = owner.lock();
        const auto selection = active ? active->selection() : nullptr;
        if (selection && !selection->selectedItems().empty())
        {
            if (const auto material = selection->selectedItems().front()->lockMaterial())
            {
                return material->materialAttributes();
            }
        }
        return std::nullopt;
    });
}

void LibraryWorkspace::init(bg2e::ui::UserInterface& ui, uint32_t width, uint32_t height)
{
    try
    {
        _state->initializeDefault(bg2e::base::PlatformTools::defaultLibraryPath());
    }
    catch (const std::exception& error)
    {
        _status = std::string("Could not open the default library: ") + error.what();
    }
    const auto weak = weak_from_this();
    if (command::library::LibraryBrowserState::canSwitch())
    {
        _editor.browser().onOpenLibrary([weak](const auto& file)
        {
            if (const auto owner = weak.lock())
            {
                owner->openLibrary(file);
            }
        });
    }
    _editor.onAddFromScene([weak]
    {
        if (const auto owner = weak.lock())
        {
            owner->exportSelectedModel();
        }
    });

    _editor.onAddPrefabFromScene([weak](auto parent)
    {
        if (const auto owner = weak.lock())
        {
            owner->exportSelection(true, parent);
        }
    });

    _editor.setCaptureContext([delegate = _delegate](auto operation, auto canceled)
    {
        const auto owner = delegate.lock();
        if (!owner || !owner->stage())
        {
            canceled();
            return;
        }
        const auto generation = owner->stage()->document().generation;
        owner->enqueueRendererUpdate(owner->rendererGeneration(),
            [delegate, generation, operation = std::move(operation), canceled](auto& renderer)
            {
                const auto active = delegate.lock();
                const auto stage = active ? active->stage() : nullptr;
                if (!stage || stage->document().generation != generation)
                {
                    canceled();
                    return;
                }
                const auto selection = active->selection();
                operation(renderer, selection.get(), stage->camera());
            }, canceled);
    });

    _toolbar.setTitle("Library tools");
    _properties.setTitle("Library Properties");
    _material.setTitle("Material Modifier");
    _catalogStatus = std::make_shared<bg2e::ui::StatusItem>();
    _operationStatus = std::make_shared<bg2e::ui::StatusItem>();
    _statusBar.addItem(_catalogStatus);
    _statusBar.addItem(_operationStatus, bg2e::ui::StatusBar::AlignRight);

    _catalog.setDrawFunction([weak, &ui]
    {
        if (const auto owner = weak.lock())
        {
            bg2e::ui::Group::beginDisabled(owner->_exportPending);
            owner->_editor.drawBrowser(ui);
            bg2e::ui::Group::endDisabled();
        }
    });
    _properties.setDrawFunction([weak]
    {
        if (const auto owner = weak.lock())
        {
            bg2e::ui::Group::beginDisabled(owner->_exportPending);
            owner->_editor.drawProperties();
            bg2e::ui::Group::endDisabled();
        }
    });
    _material.setDrawFunction([weak]
    {
        if (const auto owner = weak.lock())
        {
            bg2e::ui::Group::beginDisabled(owner->_exportPending);
            owner->_editor.drawMaterial();
            bg2e::ui::Group::endDisabled();
        }
    });

    _workspace.setToolBarHeight(68);
    _workspace.leftPanelSize().min = 300;
    _workspace.rightPanelSize().min = 330;
    _workspace.bottomPanelSize().relative = 0.30f;
    _workspace.hideRightPanel();
    _workspace.setup(width, height, &_toolbar, &_properties, &_material, &_catalog, &_statusBar);
}

void LibraryWorkspace::configureToolbar(bg2e::ui::WorkspaceCollection& workspaces)
{
    if (!command::library::LibraryBrowserState::canSwitch())
    {
        workspaces.configureToolbar(LibrarySlot, _toolbar,
            {.left = {"library.resources"}, .right = {"workspace.scene"}},
            bg2e::base::PlatformTools::settingsPath() / "composer-sdk-library-tools.toolbar");
        return;
    }
    workspaces.configureToolbar(LibrarySlot, _toolbar,
        {.left = {"library.open", "library.resources"}, .right = {"workspace.scene"}},
        bg2e::base::PlatformTools::settingsPath() / LibraryToolbarPreferences);
}

void LibraryWorkspace::draw(uint32_t width, uint32_t height)
{
    const auto delegate = _delegate.lock();
    if (!delegate)
    {
        return;
    }
    if (delegate->sceneLoading())
    {
        delegate->drawSceneLoader();
        return;
    }
    const auto session = _state->session();
    _editor.setSession(session);
    std::string catalogTitle = "Library Catalog";
    if (session)
    {
        const auto path = session->path().u8string();
        catalogTitle += " - ";
        catalogTitle.append(reinterpret_cast<const char*>(path.data()), path.size());
    }
    _catalog.setTitle(catalogTitle + "###Library Catalog");
    const auto selection = _editor.browser().selection();
    _workspace.setRightPanelVisible(selection.size() == 1 && selection.front()->type() == bg2e::lib::NodeType::Material);
    _workspace.resize(width, height);
    delegate->setLogicalExtent(width, height);
    _catalogStatus->setText(session ? session->path().filename().string() : "No library open");
    _operationStatus->setText(_status.empty() ? delegate->status() : _status);
    _workspace.draw();
    _editor.drawViewportCapture(_properties.positionX() + _properties.width(),
        _toolbar.positionY() + _toolbar.height(),
        _workspace.rightPanelVisible() ? _material.positionX() : float(width), _catalog.positionY());
    _editor.drawDialogs();
}

void LibraryWorkspace::releaseCaptureResources()
{
    _editor.releaseCaptureResources();
}

bool LibraryWorkspace::available() const
{
    return !_exportPending && !_editor.hasOpenDialog() && !_editor.captureInProgress();
}

bool LibraryWorkspace::libraryOpen() const
{
    return static_cast<bool>(_state->session());
}

void LibraryWorkspace::chooseLibrary()
{
    if (!command::library::LibraryBrowserState::canSwitch() || !available())
    {
        return;
    }
    try
    {
        const auto file = bg2e::app::FileDialog::getOpenFilePath({{"Libraries", "json"}});
        if (!file.empty())
        {
            openLibrary(file);
        }
    }
    catch (const std::exception& error)
    {
        _status = error.what();
    }
}

void LibraryWorkspace::openLibrary(const fs::path& file)
{
    if (const auto delegate = _delegate.lock(); delegate && available())
    {
        _status.clear();
        delegate->openLibrary(_state, file);
    }
}

bool LibraryWorkspace::canCloseLibrary() const
{
    return command::library::LibraryBrowserState::canSwitch() && available() && _state->hasAlternateLibrary();
}

void LibraryWorkspace::closeLibrary()
{
    if (canCloseLibrary())
    {
        openLibrary({});
    }
}

void LibraryWorkspace::openResources()
{
    if (available() && libraryOpen())
    {
        _editor.openResources();
    }
}

void LibraryWorkspace::exportSelectedModel()
{
    exportSelection(false, std::nullopt);
}

void LibraryWorkspace::exportSelection(bool prefab, std::optional<bg2e::lib::NodeHandle> parent)
{
    auto delegate = _delegate.lock();
    const auto stage = delegate ? delegate->stage() : nullptr;
    const auto selection = delegate ? delegate->selection() : nullptr;
    auto* node = selection ? selection->selectedNode() : nullptr;
    if (!available() || !libraryOpen() || !stage || !stage->document().root || !stage->document().commands)
    {
        return;
    }
    if (!node || !stage->contains(node))
    {
        _status = prefab ? "Select a scene branch to export as a prefab." :
            "Select a drawable in the scene to add it to the library.";
        return;
    }
    if (!prefab && node->drawableInstance())
    {
        _status = "Select the source drawable. A drawable instance shares its model and cannot be exported to the library.";
        return;
    }
    if (!prefab && (!node->drawable() || !node->drawable()->drawable()))
    {
        _status = "The selected node does not own an exportable drawable.";
        return;
    }

    const auto weak = weak_from_this();
    const auto generation = stage->document().generation;
    const auto target = node->weak_from_this();
    const auto catalog = _state->session();
    const auto snapshot = catalog->snapshot();
    const auto state = stage->document().commands->history().documentState();
    _exportPending = true;
    _status = prefab ? "Exporting prefab…" : "Exporting model…";
    try
    {
        delegate->enqueueRendererUpdate(delegate->rendererGeneration(),
            [weak, stage = std::weak_ptr(stage), target, generation, catalog, snapshot, state, prefab, parent](auto&)
            {
                const auto owner = weak.lock();
                if (!owner)
                {
                    return;
                }
                owner->_exportPending = false;
                try
                {
                    if (owner->_state->session() != catalog || catalog->snapshot() != snapshot)
                    {
                        throw std::runtime_error("The active library changed before export.");
                    }
                    const auto activeStage = stage.lock();
                    const auto model = target.lock();
                    if (!activeStage || activeStage->document().generation != generation || !model ||
                        !activeStage->contains(model.get()) || !activeStage->document().commands ||
                        activeStage->document().commands->history().documentState() != state ||
                        (!prefab && (!model->drawable() || !model->drawable()->drawable())))
                    {
                        throw std::runtime_error("The selected drawable is no longer available.");
                    }
                    if (prefab)
                    {
                        const auto cache = model->drawableCacheContext();
                        if (!cache || !cache->active())
                        {
                            throw std::runtime_error("Scene cache is unavailable for prefab export");
                        }
                        const auto result = bg2e::db::LibraryPrefab::importSubtree(*catalog, parent, *model,
                            cache->engine(), model->name().empty() ? "Prefab" : model->name());
                        owner->_editor.browser().setSearch({});
                        owner->_editor.browser().select(*result.added.at(0).get());
                        owner->_status = result.warnings.empty() ? "" : result.warnings.front().message;
                        return;
                    }
                    const auto drawable = model->drawable()->drawable();
                    const auto name = drawable->name().empty() ? model->name() : drawable->name();
                    auto staging = std::make_shared<ExportDirectory>();
                    const auto file = staging->path / "model.bg2";
                    if (!activeStage->exportModels({model}, file, false))
                    {
                        throw std::runtime_error("The selected drawable could not be exported.");
                    }
                    owner->_editor.importModels({{file, name}}, staging);
                    owner->_status.clear();
                }
                catch (const std::exception& error)
                {
                    owner->_status = error.what();
                }
            },
            [weak]
            {
                if (const auto owner = weak.lock())
                {
                    owner->_exportPending = false;
                    owner->_status = "The renderer changed before the model could be exported.";
                }
            });
    }
    catch (const std::exception& error)
    {
        _exportPending = false;
        _status = error.what();
    }
}

}
