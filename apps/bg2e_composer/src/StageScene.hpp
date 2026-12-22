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

#include "Document.hpp"
#include "command/SceneRetention.hpp"
#include <bg2e/db/scene_gltf.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/db/mesh_obj.hpp>

#include <bg2e/draw/Drawable.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>
#include <bg2e/utils/ViewpointAnalyzer.hpp>

#include <memory>
#include <functional>
#include <vector>
#include <map>

namespace bg2e_composer {

struct ImportRequest;

enum class SceneChoice { MainCamera, MainPlayer, NoPlayer, AutomaticPlayer };

class StageScene {
  public:
    explicit StageScene(bg2e::draw::Engine* engine);

    std::shared_ptr<bg2e::scene::Node> create(std::shared_ptr<command::Dispatcher> commands);
    void cleanup();

    void resetCamera();
    bool frameNode(bg2e::scene::Node* node);
    bool frameBounds(const glm::vec3& center, const glm::vec3& halfSize);
    std::vector<bg2e::utils::ViewSample> analyzeBestView(bg2e::scene::Node* node);
    void applyViewpoint(const bg2e::utils::CameraCandidate& candidate);
    bg2e::scene::OrbitCameraComponent* orbitCamera() const;
    const std::vector<bg2e::utils::AnalyzedSubmesh>& analyzedSubmeshes() const;
    std::shared_ptr<bg2e::scene::Node> load(const std::filesystem::path& path,
        std::shared_ptr<bg2e::json::JsonNode> schema = {}, bool realizeResources = true);
    void adopt(std::shared_ptr<bg2e::scene::Node> candidate, const std::filesystem::path& source,
        std::shared_ptr<command::Dispatcher> commands, std::function<void(bool restoring)> rebind = {});
    // Returns true only for a complete save. Partial saves show a warning and
    // retain dirty state; failures show an error. Neither permits replacement.
    bool save(const std::filesystem::path& path, bool destinationConfirmed = false, bool recoverySnapshot = false);
    bool saveVolumeSnapshot(const std::filesystem::path& confirmedPath);

    // A detached CPU-only document for saving before a replacement is confirmed.
    static std::shared_ptr<bg2e::scene::Node> projectSceneRoot();

    // Call only at a stopped renderer boundary. Candidates stay detached until
    // publication; imports preserve the current document and its save path.
    std::shared_ptr<bg2e::scene::Node> newDocumentRoot();
    std::shared_ptr<bg2e::scene::Node> prepareImport(const std::filesystem::path& path,
        float unitsScale = 1.0f, bool sourceIsZUp = false,
        bg2e::scene::SceneProgressCallback progress = nullptr,
        const bg2e::db::GltfDocument* gltf = nullptr,
        std::shared_ptr<bg2e::json::JsonNode> schema = {},
        const bg2e::db::Bg2Mesh* bg2 = nullptr, const bg2e::db::ObjMesh* obj = nullptr,
        const ImportRequest* request = nullptr);
    bool exportModels(const std::vector<std::shared_ptr<bg2e::scene::Node>>& nodes,
        const std::filesystem::path& destination, bool batch);
    void refreshCamera(bool preserveControllers = false);
    void validateEditingGraph(bool prepareCameraState = true);

    struct EditingState {
        std::weak_ptr<bg2e::scene::Node> camera;
        std::weak_ptr<bg2e::scene::Node> player;
        bool explicitPlayer = false;
        std::weak_ptr<bg2e::scene::EnvironmentComponent> environment;
        bool explicitEnvironment = false;
        bool fillEnabled = false;
        std::map<std::string, std::weak_ptr<bg2e::scene::EnvironmentComponent>> knownEnvironments;
    };
    EditingState editingState() const;
    void restoreEditingState(const EditingState& state);
    void cleanupRetainedNode(const std::shared_ptr<bg2e::scene::Node>& node);
    void discardCandidate(const std::shared_ptr<bg2e::scene::Node>& candidate) noexcept;
    void releaseRetired();
    std::shared_ptr<command::SceneRetention> retainForCommand(const std::shared_ptr<bg2e::scene::Node>& node);
    std::shared_ptr<command::SceneRetention> retainForCommand(const std::shared_ptr<bg2e::scene::Component>& component);
    // Only for a validated prepared preset whose command owns GPU snapshots.
    std::shared_ptr<command::SceneRetention> retainPreparedEnvironment(const std::shared_ptr<bg2e::scene::Node>& node);
    std::shared_ptr<bg2e::scene::Node> floorNode() const
    {
        return _floor;
    }

    void prepareTools(std::shared_ptr<bg2e::scene::Node> root = {});
    std::shared_ptr<bg2e::scene::Node> createPrimitive(unsigned kind);
    void placeNewNode(bg2e::scene::Node& node, bg2e::scene::Node& parent) const;
    void prepareCommandCandidate(const std::shared_ptr<bg2e::scene::Node>& node);
    bool contains(bg2e::scene::Node* node) const;
    std::shared_ptr<bg2e::scene::Node> fillLightNode() const
    {
        return _fillLight;
    }

    bool fillLightEnabled() const
    {
        return _fillLight && _fillLight->light() && _fillLight->enabled();
    }
    bool floorVisible() const
    {
        return _floor && _floor->enabled();
    }
    float floorHeight() const;
    std::shared_ptr<bg2e::scene::Node> environmentNode() const;
    // Inspector clone replacement is an edit, not a newly added candidate.
    void environmentComponentReplaced(bg2e::scene::Node& node);
    std::shared_ptr<bg2e::scene::Node> environmentPreset() const;
    void validateEnvironmentPreset(const std::shared_ptr<bg2e::scene::Node>& preset) const;

    bg2e::scene::Scene* sceneObject() const
    {
        return _scene.get();
    }
    bg2e::scene::CameraComponent* camera() const
    {
        return _camera ? _camera->camera() : nullptr;
    }

    const Document& document() const
    {
        return _document;
    }

    bg2e::app::CommandResult markModified(bg2e::app::CommandCompatibility compatibility)
    {
        return _document.markModified(compatibility);
    }

    void retireCommands()
    {
        _document.commands.reset();
    }
    void synchronizeDirty()
    {
        _document.synchronizeDirty();
    }

  private:
    void addDefaultContents(const std::shared_ptr<bg2e::scene::Node>& root);
    std::shared_ptr<bg2e::scene::Node> prepareImportWithCache(const std::filesystem::path& input,
        float unitsScale, bool sourceIsZUp, bg2e::scene::SceneProgressCallback progress,
        const bg2e::db::GltfDocument* gltf, std::shared_ptr<bg2e::json::JsonNode> schema,
        const bg2e::db::Bg2Mesh* bg2, const bg2e::db::ObjMesh* obj,
        std::shared_ptr<bg2e::draw::DrawableCache> cache, const ImportRequest* request = nullptr);
    std::shared_ptr<bg2e::scene::Node> emptyDocumentRoot() const;

    std::shared_ptr<bg2e::scene::Node> prepareScene(const std::filesystem::path& path,
        bool requireCamera, bg2e::scene::SceneProgressCallback progress,
        std::shared_ptr<bg2e::json::JsonNode> schema, bool realizeResources,
        std::shared_ptr<bg2e::draw::DrawableCache> cache);
    void prepareCameras(const std::shared_ptr<bg2e::scene::Node>& root, bool allowFallback = true) const;
    void refreshEnvironment(bool reset = false);

    void addDrawable(const char* name, std::shared_ptr<bg2e::draw::Drawable> drawable,
        const glm::vec3& position);

    std::shared_ptr<bg2e::scene::Scene> _scene;
    std::shared_ptr<bg2e::scene::Node> _floor;
    std::shared_ptr<bg2e::scene::Node> _fillLight;
    Document _document;
    std::shared_ptr<bg2e::scene::Node> _model;
    std::vector<std::shared_ptr<bg2e::scene::Node>> _retired;
    std::vector<std::shared_ptr<command::SceneRetention>> _commandRetained;
    bg2e::draw::Engine* _engine;
    std::shared_ptr<bg2e::scene::Node> _root;
    std::shared_ptr<bg2e::scene::Node> _camera;
    std::weak_ptr<bg2e::scene::Node> _loadedCamera;
    std::weak_ptr<bg2e::scene::Node> _loadedPlayer;
    bool _loadedPlayerSelected = false;
    std::map<std::string, std::weak_ptr<bg2e::scene::EnvironmentComponent>> _knownEnvironmentNodes;
    std::vector<std::shared_ptr<bg2e::draw::Drawable>> _drawables;
    std::unique_ptr<bg2e::utils::ViewpointAnalyzer> _viewpointAnalyzer;
};

}
