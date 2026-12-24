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

#include <bg2e/db/LibraryEditSession.hpp>
#include <bg2e/db/prefab.hpp>

namespace bg2e::db::detail {

// Only a fully bound prefab can participate in structural edits and history.
BG2E_API bool isBoundPrefabRoot(const scene::Node& node) noexcept;

// A typed target keeps the active session alive until the catalog commit.
struct LibraryPrefabTarget {
    std::shared_ptr<LibraryEditSession> session;
    std::optional<lib::NodeHandle> parent;
    LibraryEditResult result;
};

// Internal editor bridge. Serialize all access except cancel(). Keep source,
// engine and callback alive until destruction on the owner after worker join.
class BG2E_API PrefabOperation {
  public:
    enum class Step { Worker, Owner, Ready, Complete, Cancelled, Failed };

    PrefabOperation(std::filesystem::path path, draw::Engine* engine,
        std::shared_ptr<draw::DrawableCache> cache, scene::SceneProgressCallback notify);
    PrefabOperation(scene::Node& source, draw::Engine& engine, std::filesystem::path path,
        scene::SceneProgressCallback notify);
    PrefabOperation(scene::Node& source, draw::Engine& engine, LibraryPrefabTarget& target,
        scene::SceneProgressCallback notify);
    ~PrefabOperation();

    Step next() const noexcept;
    const SceneSaveReport& report() const;
    std::shared_ptr<scene::Node> candidate() const;

    // After the initial save worker, before capture. Cancel on refusal.
    std::filesystem::path replacementDirectory() const;

    void advance() noexcept;
    void cancel() noexcept;
    void accept() noexcept;
    bool finish() noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

}
