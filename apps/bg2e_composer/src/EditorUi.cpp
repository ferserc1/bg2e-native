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
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include "actions/ActionRegistry.hpp"
#include "workspaces/common/SettingsWindows.hpp"
#include "workspaces/common/WorkspaceSlots.hpp"
#include "workspaces/library/LibraryWorkspace.hpp"
#include "workspaces/scene/SceneWorkspace.hpp"

#include <bg2e/app/MainLoop.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/ui/Button.hpp>
#include <bg2e/ui/Layout.hpp>
#include <bg2e/ui/Text.hpp>
#include <bg2e/ui/Value.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/ui/SnappingWidget.hpp>
#include <bg2e/ui/UserInterface.hpp>

namespace bg2e_composer {

EditorUi::EditorUi(const std::shared_ptr<AppDelegate>& delegate)
    : _delegate(delegate),
      _settings(std::make_shared<workspaces::common::SettingsWindows>(delegate)),
      _scene(std::make_shared<workspaces::scene::SceneWorkspace>(delegate, _settings)),
      _library(std::make_shared<workspaces::library::LibraryWorkspace>(delegate, _scene->libraryState()))
{
    registerProjectTools(_scene->_projectTools);
    _workspaces.registerWorkspace(workspaces::SceneSlot, _scene->layout());
    _workspaces.registerWorkspace(workspaces::GeometryBuilderSlot, _volume);
    _workspaces.registerWorkspace(workspaces::LibrarySlot, _library->layout());
    _workspaces.registerWorkspace(workspaces::SimulationSlot, _simulation);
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
    _simulationToolbar.setTitle("Simulation tools");
    _simulationToolbar.options.noClose = true;
    _simulation.setToolBarHeight(68);
    _simulation.setup(uiWidth(), uiHeight(), &_simulationToolbar, nullptr, nullptr, nullptr);
    _simulation.setViewportTools([this] { drawSimulationTools(); });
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
    _workspaces.configureToolbar(workspaces::SimulationSlot, _simulationToolbar,
        {.left = {}, .right = {"simulation.stop"}},
        bg2e::base::PlatformTools::settingsPath() / workspaces::SimulationToolbarPreferences);
    _workspaces.activate(workspaces::SceneSlot);
    _workspaces.bindShortcuts(bg2e::app::MainLoop::shortcuts());

    if (const auto delegate = _delegate.lock())
    {
        delegate->_simulationStopped = [weak = weak_from_this()]
        {
            if (const auto ui = weak.lock())
            {
                ui->_workspaces.activate(workspaces::SceneSlot);
                ui->_releaseWorkspaceFocus = true;
            }
        };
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
    if ((destination != workspaces::SceneSlot && destination != workspaces::LibrarySlot &&
        destination != workspaces::SimulationSlot) ||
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
                if (destination == workspaces::SimulationSlot)
                {
                    if (!delegate->startSimulation())
                    {
                        return;
                    }
                }
                else
                {
                    delegate->stopSimulation();
                }
                ui->_workspaces.activate(destination);
                delegate->setLibraryWorkspaceActive(destination == workspaces::LibrarySlot);
                ui->_releaseWorkspaceFocus = true;
            };
        }, command::WorkspaceHistory::Preserve);
}

void EditorUi::releaseSimulationCursor()
{
    if (auto delegate = _delegate.lock(); delegate && delegate->_simulation)
    {
        if (!delegate->_simulation->releaseIfNeeded())
        {
            delegate->_status = "Unable to release the mouse cursor";
        }
    }
}

void EditorUi::drawSimulationTools()
{
    using namespace bg2e::ui;
    const auto delegate = _delegate.lock();
    if (!delegate || !delegate->_simulation)
    {
        return;
    }
    auto& session = *delegate->_simulation;
    Text::text("Simulation running  |  Domains: " + std::to_string(session.domainCount()));
    auto* scene = session.scene();
    const auto players = scene->players();
    if (!players.empty())
    {
        std::vector<std::string> names{"No player"};
        uint32_t selected = 0;
        for (auto* player : players)
        {
            names.push_back(std::to_string(names.size()) + ". " + player->ownerNode()->name());
            if (player == scene->activePlayer())
            {
                selected = static_cast<uint32_t>(names.size() - 1);
            }
        }
        if (Value::comboBox("Active player", names, selected, false, true))
        {
            std::weak_ptr<bg2e::scene::Node> target;
            if (selected)
            {
                target = players.at(selected - 1)->ownerNode()->shared_from_this();
            }
            delegate->_previewAction = [target, selected](SimulationSession& current)
            {
                if (!selected)
                {
                    current.scene()->setActivePlayer(nullptr);
                }
                else if (auto node = target.lock(); node && node->scene() == current.scene())
                {
                    if (auto* player = node->getComponent<bg2e::scene::PlayerControllerComponent>())
                    {
                        current.scene()->setActivePlayer(player);
                    }
                }
            };
        }
    }
    if (session.mouseInputCaptured())
    {
#if defined(__APPLE__)
        Text::text("Option+Esc to release cursor  |  Esc to stop");
#else
        Text::text("Alt+Esc to release cursor  |  Esc to stop");
#endif
    }
    else if (session.captureSuspended())
    {
        Text::text("Click the viewport to resume mouse capture");
    }
    if (!session.domainCount())
    {
        return;
    }
    Button::checkBox("Preview controls", &_showSimulationTools);
    if (!_showSimulationTools)
    {
        return;
    }
    auto& action = delegate->_previewAction;
    std::vector<std::string> labels;
    for (size_t i = 0; i < session.domainCount(); ++i)
    {
        labels.push_back(session.domainNode(i).name());
    }
    if (_domainIndex >= labels.size())
    {
        _domainIndex = 0;
    }
    Value::comboBox("Domain", labels, _domainIndex, false, true);
    const auto index = _domainIndex;
    auto& domain = session.domainNode(index);
    const auto limit = domain.getComponent<bg2e::scene::PhysicsDomainComponent>()->suspensionDistance();
    Text::text(session.suspended(index) ? "Suspended" : "Active");
    if (limit > 0)
    {
        auto* camera = session.preview->scene()->mainCamera()->ownerNode();
        const auto distance = glm::distance(camera->worldPosition(), domain.worldPosition());
        Text::text("Camera " + std::to_string(distance) + " m / " + std::to_string(limit) + " m");
    }
    if (Button::button("X -1 m"))
    {
        action = [index](SimulationSession& s) { s.moveDomain(index, -1, 0); };
    }
    if (Button::button("X +1 m", true))
    {
        action = [index](SimulationSession& s) { s.moveDomain(index, 1, 0); };
    }
    if (Button::button("Yaw +15°", true))
    {
        action = [index](SimulationSession& s) { s.moveDomain(index, 0, 15); };
    }
    if (auto* visitor = session.visitor(); visitor && visitor->getComponent<bg2e::scene::CharacterControllerComponent>())
    {
        if (Button::button("Transfer visitor here", false, visitor->parent() == &domain))
        {
            action = [index](SimulationSession& s) { s.transfer(*s.visitor(), index); };
        }
        if (Button::button("Teleport up 1 m"))
        {
            action = [](SimulationSession& s)
            {
                const auto feet = glm::dvec3(s.visitor()->transform()->matrix()[3]);
                s.teleportVisitor(feet + glm::dvec3(0, 1, 0));
            };
        }
    }
    else if (Button::button("Camera back 1 m"))
    {
        action = [](SimulationSession& s) { s.moveCamera(-1); };
    }
    if (!session.visitor() && Button::button("Forward 1 m", true))
    {
        action = [](SimulationSession& s) { s.moveCamera(1); };
    }

    const auto& bodies = session.rigidOwners();
    if (!bodies.empty())
    {
        labels.clear();
        for (auto* body : bodies)
        {
            labels.push_back(body->name());
        }
        if (_bodyIndex >= bodies.size())
        {
            _bodyIndex = 0;
        }
        Value::comboBox("Body", labels, _bodyIndex, false, true);
        const auto body = _bodyIndex;
        auto* node = bodies.at(body);
        Text::text("Current domain: " + node->parent()->name());
        if (Button::button("Transfer to selected domain", false, node->parent() == &domain))
        {
            action = [body, index](SimulationSession& s)
            {
                s.transfer(*s.rigidOwners().at(body), index);
            };
        }
        using Rigid = bg2e::scene::RigidBodyComponent;
        if (node->getComponent<Rigid>()->settings().mode == Rigid::Mode::Kinematic)
        {
            if (Button::button("Move platform +2 m on X in 2 s"))
            {
                action = [body](SimulationSession& s) { s.drivePlatform(*s.rigidOwners().at(body)); };
            }
            if (Button::button("Raise platform +2 m in 2 s"))
            {
                action = [body](SimulationSession& s) { s.raisePlatform(*s.rigidOwners().at(body)); };
            }
        }
    }
    if (!delegate->_previewMessage.empty())
    {
        Text::text(delegate->_previewMessage);
    }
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
    else if (_workspaces.activeWorkspace() == &_simulation)
    {
        delegate->setLogicalExtent(uiWidth(), uiHeight());
        _simulation.resize(uiWidth(), uiHeight());
        _simulation.draw();
    }
    else if (_workspaces.activeWorkspace() == &_scene->layout())
    {
        if (delegate->_showScenePanel)
        {
            delegate->_showScenePanel = false;
            const auto node = delegate->_pendingTreeReveal.lock();
            if (node && delegate->selection() && delegate->selection()->isSelected(node.get()) &&
                !_scene->layout().rightPanelVisible())
            {
                _scene->layout().showRightPanel();
                _scene->layout().resize(uiWidth(), uiHeight());
            }
        }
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
