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

#include "EditorUi.hpp"
#include "actions/ActionRegistry.hpp"
#include "workspaces/common/SettingsWindows.hpp"
#include "workspaces/common/WorkspaceSlots.hpp"
#include "workspaces/library/LibraryWorkspace.hpp"
#include "workspaces/scene/SceneWorkspace.hpp"

#include <bg2e/app/MainLoop.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/ui/Button.hpp>
#include <bg2e/ui/Layout.hpp>
#include <bg2e/ui/SnappingWidget.hpp>
#include <bg2e/ui/UserInterface.hpp>

namespace bg2e_composer {

EditorUi::EditorUi(const std::shared_ptr<AppDelegate>& delegate)
    : _delegate(delegate),
      _settings(std::make_shared<workspaces::common::SettingsWindows>(delegate)),
      _scene(std::make_shared<workspaces::scene::SceneWorkspace>(delegate, _settings)),
      _library(std::make_shared<workspaces::library::LibraryWorkspace>(delegate, _scene->libraryState()))
{
    _workspaces.registerWorkspace(workspaces::SceneSlot, _scene->layout());
    _workspaces.registerWorkspace(workspaces::GeometryBuilderSlot, _volume);
    _workspaces.registerWorkspace(workspaces::LibrarySlot, _library->layout());
}

void EditorUi::init(bg2e::draw::Engine* engine, bg2e::ui::UserInterface* session)
{
    _about.setLogo(bg2e::base::PlatformTools::assetPath() / "logo_2a.png");
    _about.setApplication("bg2 engine - Composer", "Copyright 2026 - Fernando Serrano Carpena");

    _settings->init(*session);
    _scene->init(engine, session, uiWidth(), uiHeight());
    _library->init(*session, uiWidth(), uiHeight());
    if (const auto delegate = _delegate.lock())
    {
        delegate->_libraryCaptureCleanup = [library = std::weak_ptr(_library)]
        {
            if (const auto active = library.lock())
            {
                active->releaseCaptureResources();
            }
        };
    }
    _volumeToolbar.setTitle("Volume tools");
    _volumeToolbar.options.noClose = true;
    _volumeTools.setTitle("Volume");
    _volumeTools.options.noClose = true;
    _volumeTools.setDrawFunction([this] { drawVolumeTools(); });
    _volume.setToolBarHeight(68);
    _volume.leftPanelSize().min = 300;
    _volume.setup(uiWidth(), uiHeight(), &_volumeToolbar, &_volumeTools, nullptr, nullptr);

    const auto weak = _delegate;
    const auto makeSnappingDrawer = [weak]
    {
        // Window copies its draw callback. Keep ImGui identity and input state
        // on a persistent widget, with one instance per workspace.
        return [weak, widget = std::make_shared<bg2e::ui::SnappingWidget>()]
        {
            if (const auto delegate = weak.lock())
            {
                auto& preferences = delegate->snappingPreferences();
                auto settings = preferences.settings();
                if (widget->draw(settings) && preferences.setSettings(settings))
                {
                    if (const auto selection = delegate->selection())
                    {
                        selection->setLinearSnapSettings(preferences.settings());
                    }
                }
            }
        };
    };
    _scene->layout().setViewportTools([weak, drawSnapping = makeSnappingDrawer()]
    {
        if (const auto delegate = weak.lock())
        {
            using bg2e::manipulation::TransformGizmoMode;
            struct Tool {
                const char* label;
                AppDelegate::SceneTransformMode mode;
            };
            constexpr Tool tools[] = {
                {"Translate", TransformGizmoMode::Translate},
                {"Rotate", TransformGizmoMode::Rotate},
                {"Scale", TransformGizmoMode::Scale},
                {"Transform", TransformGizmoMode::Transform},
                {"Hidden", std::nullopt}
            };
            const auto activeMode = delegate->sceneTransformMode();
            const bool available = delegate->sceneTransformModeAvailable();
            for (const auto& tool : tools)
            {
                if (bg2e::ui::Button::button(tool.label, false, !available || tool.mode == activeMode))
                {
                    delegate->setSceneTransformMode(tool.mode);
                }
                bg2e::ui::Layout::sameLine();
            }
        }
        drawSnapping();
    });
    _volume.setViewportTools([this, drawSnapping = makeSnappingDrawer()]
    {
        if (const auto delegate = _delegate.lock(); delegate && !delegate->volumeMaterialTool())
        {
            drawVolumeViewportTools(*delegate);
            bg2e::ui::Layout::sameLine();
        }
        drawSnapping();
    });

    actions::ActionRegistry(_workspaces, *this).registerActions();
    _scene->configureToolbar(_workspaces);
    _library->configureToolbar(_workspaces);
    _workspaces.configureToolbar(workspaces::GeometryBuilderSlot, _volumeToolbar,
        {.left = {}, .right = {"volume.cancel", "volume.apply"}},
        bg2e::base::PlatformTools::settingsPath() / workspaces::GeometryBuilderToolbarPreferences);
    _workspaces.activate(workspaces::SceneSlot);
    _workspaces.bindShortcuts(bg2e::app::MainLoop::shortcuts());

    if (const auto delegate = _delegate.lock())
    {
        delegate->onSettleVolumeTransform([weak = weak_from_this()]
        {
            const auto ui = weak.lock();
            return !ui || !ui->_volumeTransformEdit || ui->_volumeTransformEdit->commit();
        });
        delegate->onVolumeWorkspaceChanged([weak = weak_from_this()](bool active)
        {
            if (const auto ui = weak.lock())
            {
                ui->_workspaces.activate(active ? workspaces::GeometryBuilderSlot : workspaces::SceneSlot);
                ui->_releaseWorkspaceFocus = true;
                ui->_newVolumeMaterialName.clear();
                ui->_volumeTransformEdit.reset();
            }
        });
        delegate->onSceneShortcutScope([weak = weak_from_this()]
        {
            const auto ui = weak.lock();
            return ui && ui->_workspaces.activeSlot() == workspaces::SceneSlot;
        });
    }
}

bool EditorUi::requestWorkspace(bg2e::ui::WorkspaceMask destination)
{
    if (destination != 0 && destination == _workspaces.activeSlot())
    {
        return true;
    }
    if ((destination != workspaces::SceneSlot && destination != workspaces::LibrarySlot) ||
        uiWidth() == 0 || uiHeight() == 0 || !_library->available())
    {
        return false;
    }

    const auto delegate = _delegate.lock();
    if (delegate && delegate->volumeSessionActive())
    {
        if (destination != workspaces::SceneSlot)
        {
            return false;
        }
        delegate->cancelVolume();
        return true;
    }
    return delegate && delegate->queueWorkspaceTransition(
        [weak = weak_from_this(), destination]() -> std::function<void()>
        {
            auto ui = weak.lock();
            const auto delegate = ui ? ui->_delegate.lock() : nullptr;
            if (!ui || !delegate || !ui->_library->available() || ui->_workspaces.activeSlot() == destination)
            {
                return {};
            }
            return [ui = std::move(ui), delegate, destination]
            {
                ui->_workspaces.activate(destination);
                delegate->setLibraryWorkspaceActive(destination == workspaces::LibrarySlot);
                ui->_releaseWorkspaceFocus = true;
            };
        }, command::WorkspaceHistory::Preserve);
}

void EditorUi::drawUI()
{
    const auto delegate = _delegate.lock();
    if (!delegate)
    {
        return;
    }
    delegate->reconcileTransformKeys();
    struct WorkspaceUiScope {
        bool& active;
        ~WorkspaceUiScope()
        {
            active = false;
        }
    } scope{delegate->_drawingWorkspaceUi};
    delegate->_drawingWorkspaceUi = true;

    if (_releaseWorkspaceFocus)
    {
        bg2e::ui::UserInterface::releaseInputFocus();
        _releaseWorkspaceFocus = false;
    }
    if (_workspaces.activeWorkspace() == &_volume)
    {
        if (delegate->volumeSessionActive())
        {
            delegate->setLogicalExtent(uiWidth(), uiHeight());
            _volume.resize(uiWidth(), uiHeight());
            _volume.draw();
            if (bg2e::ui::UserInterface::wantsMouse())
            {
                delegate->clearVolumeViewportHover();
            }
        }
    }
    else if (_workspaces.activeWorkspace() == &_scene->layout())
    {
        _scene->draw(uiWidth(), uiHeight());
    }
    else if (_workspaces.activeWorkspace() == &_library->layout())
    {
        _library->draw(uiWidth(), uiHeight());
    }
    _settings->drawInterface();
    _about.draw();
}

}
