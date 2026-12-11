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

#include "../../../apps/bg2e_composer/src/Document.hpp"
#include <AppDelegate.hpp>
#include <EditorUi.hpp>
#include <actions/ActionRegistry.hpp>
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/app/PreferencesStore.hpp>
#include <workspaces/common/WorkspaceSlots.hpp>

#include <stdexcept>

namespace {

using namespace bg2e::app;
using bg2e_composer::Document;
using bg2e_composer::command::Dispatcher;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Workspace transition history contract failed");
    }
}

class SetValue final : public Command {
  public:
    SetValue(int& value, int next) : _value(value), _previous(value), _next(next)
    {
    }

    const CommandInfo& info() const noexcept override
    {
        return _info;
    }

    CommandMemory memory() const override
    {
        return {};
    }

    CommandResult execute() noexcept override
    {
        return redo();
    }

    CommandResult undo() noexcept override
    {
        _value = _previous;
        return {CommandStatus::Applied, {}};
    }

    CommandResult redo() noexcept override
    {
        _value = _next;
        return {CommandStatus::Applied, {}};
    }

  private:
    CommandInfo _info{"Set value", "workspace test"};
    int& _value;
    int _previous;
    int _next;
};

void exerciseEviction(bool dirty)
{
    int value = 0;
    Document doc;
    doc.generation = 7;
    doc.commands = std::make_shared<Dispatcher>(doc.generation, true,
        Dispatcher::Scheduler{}, Dispatcher::EffectHandler{}, Dispatcher::Completion{});
    auto& commands = *doc.commands;
    auto& history = commands.history();
    const CommandContext context{.generation = doc.generation};
    require(history.execute(std::make_unique<SetValue>(value, 1), context).accepted());
    if (!dirty)
    {
        require(history.markSaved().accepted());
    }
    require(history.execute(std::make_unique<SetValue>(value, 2), context).accepted());
    require(history.undo().accepted());
    doc.synchronizeDirty();
    require(doc.dirty == dirty && history.undoCount() == 1 && history.redoCount() == 1);

    require(commands.reserveCpuInteraction());
    require(!commands.discardWorkspaceHistory().accepted());
    require(!commands.settleWorkspaceHistory(bg2e_composer::command::WorkspaceHistory::Preserve).accepted());
    require(history.undoCount() == 1 && history.redoCount() == 1);
    commands.releaseCpuInteraction();

    const auto state = history.documentState();
    const auto saved = history.savedState();
    require(commands.settleWorkspaceHistory(bg2e_composer::command::WorkspaceHistory::Preserve).accepted());
    doc.synchronizeDirty();
    require(history.undoCount() == 1 && history.redoCount() == 1 && value == 1);
    require(history.documentState() == state && history.savedState() == saved && doc.dirty == dirty);
    require(commands.discardWorkspaceHistory().accepted());
    doc.synchronizeDirty();
    require(history.undoCount() == 0 && history.redoCount() == 0 && value == 1);
    require(history.documentState() == state && history.savedState() == saved && doc.dirty == dirty);

    require(history.execute(std::make_unique<SetValue>(value, 3), context).accepted());
    require(history.undoCount() == 1 && commands.discardWorkspaceHistory().accepted());
    require(history.undoCount() == 0 && history.redoCount() == 0 && value == 3);
}

void exerciseLibraryBindings()
{
    using namespace bg2e_composer;
    using namespace bg2e::ui;
    bg2e::app::MainLoop preferencesContext("org.bg2e.tests.composer-workspaces");
    // MainLoop's UI member reads this scope again during destruction.
    bg2e::app::PreferencesStore::instance().preferences("ui");
    const auto composer = std::make_shared<AppDelegate>();
    auto editor = std::make_shared<EditorUi>(composer);
    Workspace scene, volume, library;
    WorkspaceCollection collection;
    require(collection.registerWorkspace(workspaces::SceneSlot, scene));
    require(collection.registerWorkspace(workspaces::GeometryBuilderSlot, volume));
    require(collection.registerWorkspace(workspaces::LibrarySlot, library));
    actions::ActionRegistry(collection, *editor).registerActions();

    int probes = 0;
    // Registration would reject these aliases if Composer projected its
    // undo or redo shortcuts into the Library slot.
    collection.registerActions({
        {.id = "test.library.undo", .menuLabel = "Undo", .execute = [&] { ++probes; },
            .shortcut = {.key = KeyEvent::KeyZ, .cmdOrCtrlModifier = true},
            .workspaceMask = workspaces::LibrarySlot},
        {.id = "test.library.redo", .menuLabel = "Redo", .execute = [&] { ++probes; },
            .shortcut = {.shiftModifier = true, .key = KeyEvent::KeyZ, .cmdOrCtrlModifier = true},
            .workspaceMask = workspaces::LibrarySlot}
    });
    bool openRegistered = false;
    try
    {
        collection.registerActions({
            {.id = "test.library.open", .menuLabel = "Open", .execute = [] {},
                .shortcut = {.ctrlModifier = true, .key = KeyEvent::KeyO},
                .workspaceMask = workspaces::LibrarySlot}
        });
    }
    catch (const std::invalid_argument&)
    {
        openRegistered = true;
    }
    require(openRegistered);

    Shortcuts shortcuts;
    collection.bindShortcuts(shortcuts);
#if defined(__APPLE__)
    const auto modifier = KeyEvent::KeyLeftSuper;
#else
    const auto modifier = KeyEvent::KeyLeftControl;
#endif
    require(collection.activate(workspaces::LibrarySlot));
    shortcuts.keyDown(modifier);
    shortcuts.keyUp(KeyEvent::KeyZ);
    shortcuts.keyDown(KeyEvent::KeyLeftShift);
    shortcuts.keyUp(KeyEvent::KeyZ);
    require(probes == 2);
    require(collection.activate(workspaces::SceneSlot));
    shortcuts.keyUp(KeyEvent::KeyZ);
    require(collection.activate(workspaces::GeometryBuilderSlot));
    shortcuts.keyUp(KeyEvent::KeyZ);
    require(probes == 2);
}

void exerciseCompactLayout()
{
    using namespace bg2e::ui;
    Workspace workspace;
    Toolbar toolbar;
    Window left, right, bottom, status;
    workspace.leftPanelSize().min = 300;
    workspace.rightPanelSize().min = 330;
    workspace.bottomPanelSize().min = 150;
    workspace.setup(320, 220, &toolbar, &left, &right, &bottom, &status);
    require(left.width() < right.positionX());
    require(left.height() >= 0 && right.height() >= 0);
    require(left.positionY() + left.height() == bottom.positionY());
    require(bottom.positionY() + bottom.height() == status.positionY());
}

}

int main()
{
    exerciseEviction(false);
    exerciseEviction(true);
    exerciseLibraryBindings();
    exerciseCompactLayout();
}
