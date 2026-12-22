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

#include <bg2e/common.hpp>
#include <bg2e/ui/Toolbar.hpp>
#include <bg2e/ui/Window.hpp>
#include <bg2e/ui/WorkspaceMask.hpp>

#include <functional>
#include <optional>
#include <unordered_map>

namespace bg2e {
namespace ui {

class BG2E_API Workspace {
  public:
    void setup(
        uint32_t width, uint32_t height,
        Window* toolBar,
        Window* leftPanel,
        Window* rightPanel,
        Window* bottomPanel,
        Window* statusBar = nullptr);

    void resize(uint32_t width, uint32_t height);
    void setToolBarHeight(uint32_t logicalHeight);

    // Draw an optional tools row below the toolbar, anchored to the right of the viewport.
    // Pass an empty callback to remove it.
    void setViewportTools(std::function<void()> drawFunction);

    // To use the workspace draw function, the workspace windows must have
    // a draw lambda function configured
    void draw();

    inline bool isValid() const
    {
        return _viewportWidth > 0 && _viewportHeight > 0;
    }

    inline bool toolBarVisible() const
    {
        return _drawToolBar;
    }
    inline bool leftPanelVisible() const
    {
        return _drawLeftPanel;
    }
    inline bool rightPanelVisible() const
    {
        return _drawRightPanel;
    }
    inline bool bottomPanelVisible() const
    {
        return _drawBottomPanel;
    }
    inline bool statusBarVisible() const
    {
        return _drawStatusBar;
    }

    inline void toggleToolBar()
    {
        _drawToolBar = !_drawToolBar;
        updateWindows();
    }
    inline void toggleLeftPanel()
    {
        _drawLeftPanel = !_drawLeftPanel;
        updateWindows();
    }
    inline void toggleRightPanel()
    {
        _drawRightPanel = !_drawRightPanel;
        updateWindows();
    }
    inline void toggleBottomPanel()
    {
        _drawBottomPanel = !_drawBottomPanel;
        updateWindows();
    }
    inline void toggleStatusBar()
    {
        _drawStatusBar = !_drawStatusBar;
        updateWindows();
    }

    inline void showToolBar()
    {
        _drawToolBar = true;
        updateWindows();
    }
    inline void showLeftPanel()
    {
        _drawLeftPanel = true;
        updateWindows();
    }
    inline void showRightPanel()
    {
        _drawRightPanel = true;
        updateWindows();
    }
    inline void showBottomPanel()
    {
        _drawBottomPanel = true;
        updateWindows();
    }
    inline void showStatusBar()
    {
        _drawStatusBar = true;
        updateWindows();
    }

    inline void hideToolBar()
    {
        _drawToolBar = false;
        updateWindows();
    }
    inline void hideLeftPanel()
    {
        _drawLeftPanel = false;
        updateWindows();
    }
    inline void hideRightPanel()
    {
        _drawRightPanel = false;
        updateWindows();
    }
    inline void hideBottomPanel()
    {
        _drawBottomPanel = false;
        updateWindows();
    }
    inline void hideStatusBar()
    {
        _drawStatusBar = false;
        updateWindows();
    }

    inline void setToolBarVisible(bool v)
    {
        _drawToolBar = v;
        updateWindows();
    }
    inline void setLeftPanelVisible(bool v)
    {
        _drawLeftPanel = v;
        updateWindows();
    }
    inline void setRightPanelVisible(bool v)
    {
        _drawRightPanel = v;
        updateWindows();
    }
    inline void setBottomPanelVisible(bool v)
    {
        _drawBottomPanel = v;
        updateWindows();
    }
    inline void setStatusBarVisible(bool v)
    {
        _drawStatusBar = v;
        updateWindows();
    }

    struct PanelSize {
        uint32_t min = 200;
        uint32_t max = 400;
        float relative = 0.2f;
    };

    inline PanelSize& leftPanelSize()
    {
        return _leftPanelSize;
    }
    inline const PanelSize& leftPanelSize() const
    {
        return _leftPanelSize;
    }

    inline PanelSize& rightPanelSize()
    {
        return _rightPanelSize;
    }
    inline const PanelSize& rightPanelSize() const
    {
        return _rightPanelSize;
    }

    inline PanelSize& bottomPanelSize()
    {
        return _bottomPanelSize;
    }
    inline const PanelSize& bottomPanelSize() const
    {
        return _bottomPanelSize;
    }

  protected:
    Window* _toolBar = nullptr;
    Window* _leftPanel = nullptr;
    Window* _rightPanel = nullptr;
    Window* _bottomPanel = nullptr;
    Window* _statusBar = nullptr;

    float _uiScale = 1.0f;

    bool _drawToolBar = true;
    bool _drawLeftPanel = true;
    bool _drawRightPanel = true;
    bool _drawBottomPanel = true;
    bool _drawStatusBar = true;

    uint32_t _viewportWidth = 0;
    uint32_t _viewportHeight = 0;

    uint32_t _toolBarHeight = 60;
    uint32_t _statusBarHeight = 50;

    PanelSize _leftPanelSize = {
        .min = 150,
        .max = 500,
        .relative = 0.15f};
    PanelSize _rightPanelSize = {
        .min = 150,
        .max = 500,
        .relative = 0.15f};
    PanelSize _bottomPanelSize = {
        .min = 100,
        .max = 400,
        .relative = 0.20f};

    void updateWindows();

    uint32_t getPanelSize(PanelSize& size, uint32_t vpSize);

  private:
    std::optional<Window> _viewportTools;
};

class BG2E_API WorkspaceCollection {
  public:
    WorkspaceCollection() = default;
    // Copies have independent activation, shortcut bindings and toolbar setup.
    WorkspaceCollection(const WorkspaceCollection& other);
    WorkspaceCollection& operator=(const WorkspaceCollection& other);
    WorkspaceCollection(WorkspaceCollection&&) noexcept = default;
    WorkspaceCollection& operator=(WorkspaceCollection&&) noexcept = default;

    // Registered workspaces are borrowed and must outlive the collection.
    // Registration reserves a slot. Activation is explicit.
    bool registerWorkspace(WorkspaceMask slot, Workspace& workspace);
    // Returns true for a registered slot, including the already active slot.
    bool activate(WorkspaceMask slot);

    // Zero and nullptr indicate that no workspace has been activated.
    WorkspaceMask activeSlot() const;
    Workspace* activeWorkspace() const;

    // Register immutable definitions as a batch. Invalid definitions and
    // duplicate IDs throw before any action is published.
    void registerActions(std::span<const ActionDefinition> actions,
        Toolbar::MenuSeparator separator = Toolbar::MenuSeparator::None);
    void registerActions(std::initializer_list<ActionDefinition> actions,
        Toolbar::MenuSeparator separator = Toolbar::MenuSeparator::None);

    // Evaluate the provider once per opening. Entries do not join the toolbar or shortcut catalog.
    bool registerDynamicSubmenu(const std::string& path, const std::string& label,
        WorkspaceMask mask, DynamicMenuProvider provider);

    // Install the current catalog on the event router. Rebind after adding
    // actions. A router accepts one live workspace collection at a time.
    void bindShortcuts(app::Shortcuts& shortcuts);

    // Populate a fresh toolbar for a registered slot from the current catalog.
    // Call after registering actions and before enabling customization.
    // The toolbar keeps its projected catalog for its lifetime.
    // Layout IDs refer to registered actions, including those filtered out.
    void configureToolbar(WorkspaceMask slot, Toolbar& toolbar, ToolbarLayout layout) const;

    // Supply a stable, distinct preferences file for each persistent toolbar.
    // The catalog and default layout are installed before reading the file.
    void configureToolbar(WorkspaceMask slot, Toolbar& toolbar, ToolbarLayout layout,
        std::filesystem::path preferencesPath);

  private:
    struct ActionBatch {
        std::vector<std::shared_ptr<const ActionDefinition>> actions;
        Toolbar::MenuSeparator separator = Toolbar::MenuSeparator::None;
        std::vector<std::string> path;
        std::string label;
        WorkspaceMask mask = 0;
        DynamicMenuProvider provider;
    };

    std::unordered_map<WorkspaceMask, Workspace*> _workspaces;
    std::unordered_map<std::string, std::shared_ptr<const ActionDefinition>> _actions;
    std::vector<ActionBatch> _actionBatches;
    std::unordered_map<WorkspaceMask, std::filesystem::path> _toolbarPreferences;
    WorkspaceMask _activeSlot = 0;
    std::shared_ptr<WorkspaceMask> _shortcutSlot;
};

}
}
