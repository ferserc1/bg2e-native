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

#include <command/Dispatcher.hpp>
#include <command/library/OpenLibrary.hpp>

#include <bg2e/app/CommandHistory.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/utils/utils.hpp>

#include "../../../lib/src/bg2e/base/DefaultLibraryPath.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace bg2e;
using namespace bg2e_composer::command::library;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

void navigationReplay()
{
    require(LibraryBrowserState::canSwitch(), "Standalone Composer lost alternate libraries");
    auto browser = std::make_shared<LibraryBrowserState>();
    namespace fs = std::filesystem;
    struct Scratch {
        fs::path directory;
        ~Scratch()
        {
            std::error_code error;
            fs::remove_all(directory, error);
        }
    } scratch{fs::temp_directory_path() / ("bg2e-composer-library-" + utils::uniqueId())};
    fs::create_directory(scratch.directory);
    const auto suffix = fs::path("bg2e Composer") / "libraries" / "default.json";
    const auto path = base::PlatformTools::defaultLibraryPath();
    require(path.is_absolute() && path == fs::absolute(base::PlatformTools::documentsPath() / suffix),
        "Default library path changed");

    // Exercise the same path calculation with a missing Documents root. Only open scratch catalogs.
    const auto documents = scratch.directory / "Documents";
    const auto first = base::detail::standaloneLibraryPath(documents);
    require(first == fs::absolute(documents / suffix) && fs::is_empty(scratch.directory),
        "Looking up the default library created files or directories");
    const auto deployment = scratch.directory / "bin" / "native";
    fs::create_directories(deployment);
    std::ofstream(deployment / "library-location.txt") << "../../content/library/library.json\n";
    const auto expected = scratch.directory / "content" / "library" / "library.json";
    require(base::detail::developmentLibraryPath(deployment) == expected && !fs::exists(expected.parent_path()),
        "Development lookup depended on a scene or created SDK content");
    const auto second = scratch.directory / "another.json";
    browser->initializeDefault(first);
    const auto editing = browser->session();
    require(editing && editing->library().root().size() == 0 && fs::is_directory(first.parent_path() / "default"),
        "Default library was not created empty with its resource directory");

    db::LibraryNodeEdit edit;
    edit.id = "repeated";
    edit.uuid = "same";
    const auto group = editing->createGroup(std::nullopt, edit).added.front();
    const auto* a = static_cast<const lib::GroupNode*>(group.get());
    require(browser->browser().visibleNodes() == std::vector<const lib::Node*>{a},
        "The Scene browser did not see the editor's saved change");
    require(browser->browser().setCurrentGroup(a), "Could not navigate the default library");

    require(db::loadLibrary(first).library.findByIdPath("repeated"), "Default edit was not persisted");

    lib::Library alternate;
    auto node = std::make_unique<lib::GroupNode>();
    node->setId("repeated");
    node->setUuid("same");
    alternate.root().append(std::move(node));
    db::saveLibrary(alternate, second);

    bg2e_composer::command::Dispatcher dispatcher(1, true, {}, {}, {});
    auto& history = dispatcher.history();
    const auto saved = history.documentState();
    require(history.execute(std::make_unique<OpenLibrary>(browser, second)).accepted() &&
        !browser->browser().currentGroup(), "Alternate library did not open at the root");
    const auto alternateSession = browser->session();
    require(base::PlatformTools::defaultLibraryPath() == path && browser->hasAlternateLibrary() &&
        browser->session() == alternateSession, "Path lookup switched the active catalog");
    const auto& b = static_cast<const lib::GroupNode&>(alternateSession->library().root().at(0));
    require(browser->browser().setCurrentGroup(&b), "Could not navigate the alternate library");
    edit.id = "renamed";
    edit.uuid = "edited";
    editing->updateNode(group, edit);
    require(history.undo().accepted() && browser->session() == editing && browser->browser().currentGroup() == a,
        "Undo did not restore the shared default library and its renamed group");
    require(history.redo().accepted() && browser->session() == alternateSession && browser->browser().currentGroup() == &b,
        "Redo did not restore the alternate library session and its group");

    const auto removedGroup = alternateSession->handle(b);
    require(history.undo().accepted(), "Could not leave the alternate library");
    alternateSession->removeNodes({removedGroup});
    require(history.redo().accepted() && !browser->browser().currentGroup(),
        "A removed group did not fall back to the catalog root");
    require(history.execute(std::make_unique<OpenLibrary>(browser, fs::path{})).accepted() &&
        browser->session() == editing, "Closing the alternate library did not restore the default");
    require(history.documentState() == saved && !history.dirty(), "Browser history dirtied the scene document");

    LibraryBrowserState reopened;
    reopened.initializeDefault(first);
    require(!reopened.hasAlternateLibrary() && reopened.session()->library().findByIdPath("renamed"),
        "Restart after closing the alternate catalog lost the saved default library");
}

}

int main()
{
    try
    {
        navigationReplay();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
