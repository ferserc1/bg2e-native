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

#pragma once

#include "../common/SceneInspectorPanel.hpp"

#include <bg2e/app/CommandHistory.hpp>
#include <bg2e/ui/LibraryWidgets.hpp>
#include <bg2e/ui/StatusBar.hpp>
#include <bg2e/ui/Workspace.hpp>

namespace bg2e_composer {

class AppDelegate;
namespace command::library { class LibraryBrowserState; }

namespace workspaces::library {

class LibraryWorkspace final : public std::enable_shared_from_this<LibraryWorkspace> {
  public:
    LibraryWorkspace(const std::shared_ptr<AppDelegate>& delegate,
        std::shared_ptr<command::library::LibraryBrowserState> state);

    bg2e::ui::Workspace& layout() { return _workspace; }
    void init(bg2e::ui::UserInterface& ui, uint32_t width, uint32_t height);
    void configureToolbar(bg2e::ui::WorkspaceCollection& workspaces);
    void draw(uint32_t width, uint32_t height);
    void releaseCaptureResources();

    bool available() const;
    bool libraryOpen() const;
    bool canCloseLibrary() const;
    void chooseLibrary();
    void closeLibrary();
    void openResources();

  private:
    void openLibrary(const std::filesystem::path& file);
    void drawBranchSummary();
    void exportSelectedModel();
    void exportSelection(bool prefab, std::optional<bg2e::lib::NodeHandle> parent);

    std::weak_ptr<AppDelegate> _delegate;
    std::shared_ptr<command::library::LibraryBrowserState> _state;
    bg2e::ui::LibraryEditor _editor;
    bg2e::ui::Toolbar _toolbar;
    bg2e::ui::Window _properties;
    bg2e::ui::Window _inspectorWindow;
    common::SceneInspectorPanel _sceneInspector;
    std::weak_ptr<bg2e::scene::Node> _branch;
    bg2e::app::CommandDocumentState _branchState;
    std::string _branchPath;
    size_t _descendants = 0;
    bg2e::ui::Window _catalog;
    bg2e::ui::StatusBar _statusBar;
    std::shared_ptr<bg2e::ui::StatusItem> _catalogStatus;
    std::shared_ptr<bg2e::ui::StatusItem> _operationStatus;
    bg2e::ui::Workspace _workspace;
    std::string _status;
    bool _exportPending = false;
};

}
}
