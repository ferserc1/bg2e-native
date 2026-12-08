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

#include <bg2e/app/Command.hpp>
#include <bg2e/ui/LibraryWidgets.hpp>

#include <map>

namespace bg2e_composer::command::library {

class LibraryBrowserState {
  public:
    bg2e::ui::LibraryBrowser& browser() { return _browser; }
    void initializeDefault(const std::filesystem::path& path);
    std::shared_ptr<bg2e::db::LibraryEditSession> session() const;
    bool hasAlternateLibrary() const;

  private:
    friend class OpenLibrary;

    struct Catalog {
        std::shared_ptr<bg2e::db::LibraryEditSession> session;
        std::size_t retainedBytes = 0;
    };

    std::shared_ptr<const Catalog> load(const std::filesystem::path& path);
    void show(const std::shared_ptr<const Catalog>& catalog, const bg2e::lib::GroupNode* group);

    bg2e::ui::LibraryBrowser _browser;
    std::map<std::filesystem::path, std::weak_ptr<const Catalog>> _catalogs;
    std::shared_ptr<const Catalog> _default;
    std::shared_ptr<const Catalog> _catalog;
};

// Opening a catalog is recorded in scene history with no scene document impact.
// Catalogs and group bookmarks are retained independently of the files on disk.
class OpenLibrary final : public bg2e::app::Command {
  public:
    OpenLibrary(const std::shared_ptr<LibraryBrowserState>& state,
        const std::filesystem::path& path);

    const bg2e::app::CommandInfo& info() const noexcept override;
    bg2e::app::CommandMemory memory() const override;
    bg2e::app::CommandResult execute() noexcept override;
    bg2e::app::CommandResult undo() noexcept override;
    bg2e::app::CommandResult redo() noexcept override;

  private:
    struct View {
        std::shared_ptr<const LibraryBrowserState::Catalog> catalog;
        bg2e::lib::NodeHandle group;
    };

    bg2e::app::CommandResult exchange(View& from, const View& to) noexcept;

    std::weak_ptr<LibraryBrowserState> _state;
    View _before;
    View _after;
    bg2e::app::CommandInfo _info{"Open Library", "library.open",
        bg2e::app::CommandHistoryPolicy::Always, bg2e::app::CommandDocumentImpact::None};
};

}
