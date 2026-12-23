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

#include <functional>

namespace bg2e::draw { class Renderer; }
namespace bg2e::manipulation { class SelectionManager; }
namespace bg2e::scene { class CameraComponent; }

namespace bg2e::ui {

class UserInterface;

class BG2E_API LibraryBrowser {
  public:
    LibraryBrowser();
    ~LibraryBrowser();

    void setLibrary(std::shared_ptr<const lib::Library> library);
    void setLibrary(std::shared_ptr<const lib::Library> library, std::filesystem::path sourcePath);
    void setShowHidden(bool show);
    void setSearch(std::string search);
    bool setCurrentGroup(const lib::GroupNode* group);
    const lib::GroupNode* currentGroup() const;

    bool select(const lib::Node& node, bool extend = false);
    void clearSelection();
    // Borrowed pointers; keep the bound catalog alive while using them.
    std::vector<const lib::Node*> selection() const;
    std::vector<const lib::Node*> visibleNodes() const;

    void onOpenLibrary(std::function<void(const std::filesystem::path&)> callback);
    void onInsertModel(std::function<void(const lib::ModelNode&)> callback);
    void onApplyMaterial(std::function<void(const lib::MaterialNode&)> callback);
    void draw(UserInterface& ui);

  private:
    friend class LibraryEditor;
    void draw(UserInterface& ui, const std::function<void()>& editMenu, const std::string& status);
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

class BG2E_API LibraryResourcesDialog {
  public:
    LibraryResourcesDialog();
    ~LibraryResourcesDialog();

    void open(std::shared_ptr<db::LibraryEditSession> session,
        std::optional<lib::NodeHandle> parent = std::nullopt);
    void close();
    bool isOpen() const;
    void draw();

  private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

class BG2E_API LibraryMaterialEditor {
  public:
    using Capture = std::function<std::optional<base::MaterialAttributes>()>;

    LibraryMaterialEditor();
    ~LibraryMaterialEditor();

    void setTarget(std::shared_ptr<db::LibraryEditSession> session, lib::NodeHandle material);
    // The host supplies effective drawable or instance submesh attributes.
    // Return nullopt when there is no submesh available to capture.
    void onGetMaterial(Capture capture);
    bool hasPendingChanges() const;
    utils::MaterialModifier newMaterialModifier() const;
    void draw();

  private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

class BG2E_API LibraryEditor {
  public:
    LibraryEditor();
    ~LibraryEditor();
    LibraryEditor(const LibraryEditor&) = delete;
    LibraryEditor& operator=(const LibraryEditor&) = delete;

    void setSession(std::shared_ptr<db::LibraryEditSession> session);
    LibraryBrowser& browser();
    LibraryMaterialEditor& materialEditor();
    void onAddFromScene(std::function<void()> callback);
    void onAddPrefabFromScene(std::function<void(std::optional<lib::NodeHandle>)> callback);
    // By default both Add From Scene commands follow their registered callbacks.
    void setAddFromSceneEnabled(bool enabled);

    using CaptureOperation = std::function<void(draw::Renderer&, manipulation::SelectionManager*, scene::CameraComponent*)>;
    using CaptureContext = std::function<void(CaptureOperation, std::function<void()>)>;
    // The host schedules operations at the synchronized renderer update boundary.
    void setCaptureContext(CaptureContext context);
    void setMaterialPreviewModel(std::filesystem::path file);
    // Viewport bounds in logical window coordinates, excluding workspace panels.
    void drawViewportCapture(float left, float top, float right, float bottom);
    bool captureInProgress() const;
    // Release retained GPU resources before the host destroys its draw engine.
    void releaseCaptureResources();
    // Retains staged export files through any collision review when an owner is supplied.
    void importModels(const std::vector<db::LibraryModelImport>& models,
        std::shared_ptr<void> stagingOwner = {});
    void openResources();
    bool hasOpenDialog() const;

    void drawBrowser(UserInterface& ui);
    // Apply confirms a property or material draft and persists it immediately.
    void drawProperties();
    void drawMaterial();
    // Alternative to drawMaterial for a shared inspector. The scene callback
    // runs only while its tab is visible. Selecting a material opens its tab.
    void drawInspectorTabs(const std::function<void()>& drawScene);
    // Call once per frame outside the individual editor surfaces.
    void drawDialogs();

  private:
    struct Impl;
    std::shared_ptr<Impl> _impl;
};

}
