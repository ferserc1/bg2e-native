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

#include <bg2e/scene/PrimitiveDrawableComponent.hpp>
#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
#include <string_view>

#include <bg2e/scene/drawable_resources.hpp>
#include "StageScene.hpp"
#include "SimulationSession.hpp"
#include "command/scene/MetadataCommands.hpp"
#include "command/geometry/GeometryCommands.hpp"
#include "command/scene/ImportCommand.hpp"
#include <bg2e/ui/ReflectionWidget.hpp>
#include <bg2e/ui/DrawMaterialEditor.hpp>
#include "SceneImporter.hpp"
#include "ImportServer.hpp"
#include "ImportSettings.hpp"
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <bg2e/manipulation/SnappingPreferences.hpp>
#include "workspaces/volume/DraftHistory.hpp"
#include "workspaces/volume/PreviewOverlay.hpp"
#include "workspaces/volume/OperandHandles.hpp"
#include "workspaces/volume/ViewportGestures.hpp"
#include <bg2e/geobuild/RegionPicking.hpp>
#include <unordered_map>

#include <bg2e/app/InputDelegate.hpp>
#include <bg2e/app/Uv2SafeReload.hpp>
#include <bg2e/draw/DefaultRenderLoopDelegate.hpp>
#include <bg2e/draw/RenderSettingsPreferences.hpp>
#include <bg2e/bake/IntegratedBakerContext.hpp>
#include <bg2e/db/SceneResourceManager.hpp>
#include <bg2e/bake/LightmapPixels.hpp>
#include <bg2e/scene/InputVisitor.hpp>
#include <bg2e/ui/Loader.hpp>
#include <bg2e/ui/DrawableInstancesWindow.hpp>

#include <chrono>
#include <optional>
#include <exception>
#include <functional>
#include <utility>
#include <vector>
#include <bg2e/manipulation/SelectionManager.hpp>
#include <bg2e/manipulation/GizmoAndSelectionRenderer.hpp>

namespace bg2e::lib {
class MaterialNode;
class ModelNode;
}

namespace bg2e_composer {

namespace command::library { class LibraryBrowserState; }

namespace scene_item {
enum Kind : unsigned { Group, Camera, Light, Environment, Text, PhysicsDomain, Player, BoxCollider };
}

class AppDelegate final : public bg2e::draw::DefaultRenderLoopDelegate,
    public bg2e::app::InputDelegate, public std::enable_shared_from_this<AppDelegate> {
  public:
    AppDelegate();

    void cleanup() override;
    void prepareFrame() override;
    void update(const bg2e::draw::FrameContext& frame) override;
    void render(const bg2e::draw::FrameContext& frame) override;
    void fileDropped(const std::filesystem::path& path) override;

    bool mouseInputCaptured() const override
    {
        return relativeMouseMode() || (_volume && (_volume->gesture.active() || _volume->handleDrag)) || (_selection && _selection->sceneInputBlocked());
    }
    void focusLost() override;
    void keyDown(const bg2e::app::KeyEvent& keyEvent) override;
    void keyUp(const bg2e::app::KeyEvent& keyEvent) override;

    bool acceptTransformAction(bg2e::app::KeyEvent::Key key);

    // An empty mode hides the scene transform gizmo.
    using SceneTransformMode = std::optional<bg2e::manipulation::TransformGizmoMode>;
    bool sceneTransformModeAvailable() const;
    SceneTransformMode sceneTransformMode() const;
    void setSceneTransformMode(SceneTransformMode mode);

    bool volumeHandleModeAvailable() const;
    void requestVolumeHandleMode(workspaces::volume::HandleMode mode);

    void mouseMove(int x, int y) override;
    void relativeMouseMove(int dx, int dy) override;
    void mouseButtonDown(int button, int x, int y) override;
    void mouseButtonUp(int button, int x, int y) override;
    void mouseWheel(int deltaX, int deltaY) override;

    void resetCamera();
    void frameSelection();
    void analyzeBestView();
    void openDocument();
    void openDocument(const std::filesystem::path& path);
    bool canOpenDocument() const { return _stage && !_pendingIo && !sceneLoading(); }
    void newDocument();
    void asyncLoadGuarded(std::function<void(bg2e::ui::Loader*)> loadFn,
        glm::vec4 clearColor = {0, 0, 0, 1},
        std::function<void(std::exception_ptr)> onComplete = {});

    bool sceneLoading() const
    {
        return _asyncLoadInProgress || _sceneResourceLoad || _exportInProgress;
    }
    void drawSceneLoader()
    {
        _sceneLoader.draw();
    }
    void importDocument(const std::filesystem::path& path, float unitsScale = 1.0f,
        bool sourceIsZUp = false);
    void exportSelectedModels();
    void importPortablePrefab();
    void exportPortablePrefab();
    void exportLibraryPrefab(std::shared_ptr<bg2e::scene::Node> source,
        std::shared_ptr<bg2e::db::detail::LibraryPrefabTarget> target,
        std::function<void(const bg2e::db::LibraryEditResult&, const std::string&)> completion);

    bg2e::manipulation::SnappingPreferences& snappingPreferences()
    {
        return _snappingPreferences;
    }

    void cancelImports(bool remoteOnly = false);
    void setImportService(bool enabled, const std::string& port);
    bool importServiceRunning() const
    {
        return _importServer.isRunning();
    }
    uint32_t importPort() const
    {
        return _importSettings.port();
    }
    SceneImporter& imports()
    {
        return _imports;
    }
    const std::string& importStatus() const
    {
        return _importStatus;
    }
    bool confirmClose();
    void confirmQuitRequest();
    void requestQuit()
    {
        _quitPending = true;
        requestSceneFrame();
    }
    void setQuitCallback(std::function<void()> callback)
    {
        _quit = std::move(callback);
    }
    void saveDocument(bool saveAs = false);

    // Editor policy around the file-only SDK resource manager.
    void analyzeSceneResources();
    void cleanupSceneResources(bool ignoreWarnings);
    const bg2e::db::SceneResourceAnalysis* sceneResourceAnalysis() const;
    bool sceneResourceOperationAvailable() const;

    const bg2e::ui::DrawableBrowserSnapshot& drawableBrowserSnapshot() const;
    void loadDrawableIntoCache();
    void unloadCachedDrawable(bg2e::draw::DrawableResourceHandle handle);
    void createDrawableInstance(bg2e::draw::DrawableResourceHandle handle);
    void createDrawableInstanceFromOwner();
    void rebindSelectedDrawableInstance(bg2e::draw::DrawableResourceHandle handle);
    void removeSelectedDrawableInstance();
    bool canCreateDrawableInstanceFromOwner() const;


    std::shared_ptr<bg2e::manipulation::SelectionManager> selection() const
    {
        return _selection;
    }
    std::shared_ptr<StageScene> stage() const
    {
        return _stage;
    }
    void initializeTransformInteractions();
    void finishTransformInteraction(bool commit);

    void setLogicalExtent(uint32_t width, uint32_t height);
    void selectNode(std::weak_ptr<bg2e::scene::Node> node, uint32_t submesh, bool additive);
    void selectAllSubmeshes(std::weak_ptr<bg2e::scene::Node> node);
    void selectTreeNode(std::weak_ptr<bg2e::scene::Node> node, bool additive);
    void reparentNode(std::weak_ptr<bg2e::scene::Node> node,
        std::weak_ptr<bg2e::scene::Node> parent);
    void editComponent(std::weak_ptr<bg2e::scene::Node> node,
        std::weak_ptr<bg2e::scene::Component> original,
        std::shared_ptr<bg2e::scene::Component> replacement);
    bool componentEditIntent(const std::shared_ptr<bg2e::scene::Component>& component,
        bg2e::ui::EditPhase phase, uint64_t interaction, const bg2e::ui::ReflectionEditIntent& intent);
    void exportEnvironmentCapture(std::shared_ptr<bg2e::scene::EnvironmentCaptureComponent> component,
        const std::filesystem::path& folder);
    void componentAction(const std::shared_ptr<bg2e::scene::Component>& component,
        const bg2e::ui::ReflectionActionIntent& intent);
    bg2e::app::CommandResult editSubmeshMetadata(command::scene::MetadataRequest request);
    void toggleSelectionHistory();
    bool selectionHistoryEnabled() const;
    void selectPickedItem(bg2e::manipulation::SelectionItem item, bool additive,
        command::Dispatcher::Completion completion = {});
    std::shared_ptr<bg2e::scene::Node> takeTreeReveal();
    bg2e::app::CommandResult renameNode(std::weak_ptr<bg2e::scene::Node> node, const std::string& name);
    bool historyActionAvailable(bool redo) const;
    std::string historyActionLabel(bool redo) const;
    void editSceneSettings(std::shared_ptr<bg2e::draw::RenderSettingsPreferences> preferences,
        std::vector<bg2e::draw::SettingChange> changes, bg2e::draw::RenderSettingsPreferences::Completion completion);
    void undoEdit();
    void redoEdit();
    void setSceneChoice(std::weak_ptr<bg2e::scene::Node> node, SceneChoice choice);
    void setNodeEnabled(std::weak_ptr<bg2e::scene::Node> node, bool enabled);
    void addSceneItem(unsigned kind);
    bool textEditIntent(const std::shared_ptr<bg2e::scene::Component>& component,
        bg2e::ui::EditPhase phase, uint64_t interaction, const std::any& value);
    void reloadTextFonts();
    void addPrimitive(unsigned kind);
    void addProceduralPrimitive();
    bool editPrimitive(std::shared_ptr<bg2e::scene::PrimitiveDrawableComponent> primitive,
        const bg2e::scene::PrimitiveParameters& parameters);
    bool canConvertPrimitive() const;
    void convertPrimitive();
    void fixSceneComponent(std::weak_ptr<bg2e::scene::Node> node,
        std::unique_ptr<bg2e::app::Command> command);
    void addSceneComponent(std::weak_ptr<bg2e::scene::Node> node, const std::string& typeName);

    void editGeometry(command::geometry::Operation operation);
    bool geometryEditAvailable() const;
    void replaceOwnerDrawable(std::weak_ptr<bg2e::scene::DrawableComponent> target);
    void duplicateSelection();
    bool materialEditIntent(bg2e::ui::EditPhase phase, uint64_t interaction,
        const bg2e::ui::MaterialEditTargets& targets, const bg2e::ui::MaterialEditIntent& intent);
    void queueMaterialEdit(bg2e::ui::MaterialEditTargets targets, bg2e::ui::MaterialEditIntent intent,
        std::shared_ptr<bg2e::draw::MaterialBase> paste = {}, std::string label = {});
    bool valueEditAvailable() const;

    void copyMaterial();
    void pasteMaterial();
    void removeSelection();
    void applyMaterialPatch(const std::filesystem::path& path);
    void openLibrary(const std::shared_ptr<command::library::LibraryBrowserState>& browser,
        const std::filesystem::path& path);
    void insertLibraryModel(const bg2e::lib::ModelNode& node);
    void applyLibraryMaterial(const bg2e::lib::MaterialNode& node);
    void queueEnvironmentEdit(std::weak_ptr<bg2e::scene::EnvironmentComponent> target,
        bg2e::ui::ReflectionEditIntent intent);
    void environmentPreset(const std::filesystem::path& path, bool save);
    void setHighlight(float intensity);
    void setOutlineHighlight();
    void setOutlineAppearance(int thickness, const glm::vec4& color);
    void setColliderAppearance(int thickness, const glm::vec4& color);
    std::shared_ptr<bg2e::app::SafeUpdateToken> regenerateUv2(std::weak_ptr<bg2e::scene::Node> target,
        const bg2e::geo::Uv2AtlasOptions& options,
        bg2e::app::Uv2SafeReload::CompletionCallback completion);
    void startLightmapBake(std::weak_ptr<bg2e::scene::Node> target,
        const bg2e::bake::LightmapSettings& settings);
    void startLightmapBatch(bool wholeScene, const bg2e::bake::LightmapSettings& settings);
    void startLightmapTargets(std::vector<std::weak_ptr<bg2e::scene::Node>> targets,
        const bg2e::bake::LightmapSettings& settings);
    void cancelLightmapBake();
    void applyLightmapBake();
    bg2e::bake::BakeProgress lightmapBakeProgress() const;
    std::optional<bg2e::bake::LightmapResult> lightmapResult(
        const std::shared_ptr<bg2e::scene::Node>& target = {}) const;
    bool lightmapBakeActive() const;
    // Preparation returns an infallible activation for a ready destination.
    using PrepareWorkspace = std::function<std::function<void()>()>;
    bool queueWorkspaceTransition(PrepareWorkspace prepare,
        command::WorkspaceHistory history = command::WorkspaceHistory::Discard);
    bool volumeSessionActive() const;
    bool volumeEntryAvailable() const;
    const workspaces::volume::Draft* volumeDraft() const;
    glm::mat4 volumeWorldMatrix() const;
    std::string volumePreviewStatus() const;
    bool editVolumeDraft(const std::function<bool(workspaces::volume::Draft&)>& edit);
    bool volumePrimitiveEditAvailable() const;
    void centerVolume();

    enum class VolumeViewAction { Reset, FrameSelection, AnalyzeBestView };
    bool volumeViewAvailable(VolumeViewAction action) const;
    void changeVolumeView(VolumeViewAction action);
    std::string volumeViewStatus() const;
    void selectVolumeOperand(bg2e::geobuild::PrimitiveId id);
    void hoverVolumeOperand(std::optional<bg2e::geobuild::PrimitiveId> id);
    std::optional<bg2e::geobuild::PrimitiveId> viewportHoveredVolumeOperand() const;
    bool volumeMaterialTool() const;
    bool volumeGroupsAvailable() const;
    std::size_t selectedVolumeSurfaceCount() const;
    // The outer optional is empty for an empty or mixed selection.
    std::optional<std::optional<bg2e::geobuild::GroupId>> volumeSelectionMaterial() const;
    bool volumeMaterialNameAvailable(std::string_view name) const;
    bool createAndApplyVolumeMaterial(std::string name);
    bool applyVolumeMaterial(std::optional<bg2e::geobuild::GroupId> group);
    void setVolumeMaterialTool(bool material);
    workspaces::volume::HandleMode volumeHandleMode() const;
    void setVolumeHandleMode(workspaces::volume::HandleMode mode);
    bg2e::geobuild::DimensionHandle volumeDimensionHandle() const;
    void selectVolumeDimensionHandle(bg2e::geobuild::DimensionHandle handle);
    void clearVolumeViewportHover();
    void cancelVolumeInteraction();
    bool editVolumeTransform(bg2e::ui::EditPhase phase, bg2e::geobuild::PrimitiveId id, const glm::mat4& transform);
    bool canEditVolume(bg2e::scene::Node* node) const;
    void beginNewVolume();
    void editVolume(std::weak_ptr<bg2e::scene::Node> target);
    void cancelVolume();
    void applyVolume();
    bool volumePublicationAvailable() const;
    void onSettleVolumeTransform(std::function<bool()> callback)
    {
        _settleVolumeTransform = std::move(callback);
    }
    void onVolumeWorkspaceChanged(std::function<void(bool)> callback)
    {
        _volumeWorkspaceChanged = std::move(callback);
    }

    void onSceneShortcutScope(std::function<bool()> isActive)
    {
        _sceneShortcutScope = std::move(isActive);
    }

    void onSelectionChanged(std::function<void()> callback)
    {
        _selectionChanged = std::move(callback);
    }
    void onSettleUiInteractions(std::function<bool(bool)> callback)
    {
        _settleUiInteractions = std::move(callback);
    }

    void onToolsCleanup(std::function<void()> callback)
    {
        _toolsCleanup = std::move(callback);
    }

    const Document* document() const
    {
        return _stage ? &_stage->document() : nullptr;
    }
    const std::string& status() const
    {
        return _status;
    }
    const std::string& viewpointStatus() const
    {
        return _viewpointStatus;
    }

  protected:
    std::shared_ptr<bg2e::scene::Node> createScene() override;

  private:
    AppDelegate(std::shared_ptr<bg2e::manipulation::GizmoAndSelectionRenderer> overlay,
        std::shared_ptr<workspaces::volume::PreviewOverlay> volumeOverlay);
    static bg2e::draw::RendererConfiguration configuration(
        const std::shared_ptr<bg2e::manipulation::GizmoAndSelectionRenderer>& overlay,
        const std::shared_ptr<workspaces::volume::PreviewOverlay>& volumeOverlay);
    void queueInput(std::function<void()> event);
    void synchronizeSceneTransformGizmo();
    glm::ivec2 inputPosition(int x, int y) const;
    struct DeferredRead {
        enum class Kind { CopyMaterial, SaveEnvironmentPreset };
        Kind kind;
        uint64_t generation = 0;
        bg2e::manipulation::SelectionItem target;
        std::filesystem::path path;
    };
    std::vector<DeferredRead> _deferredReads;
    void processReadActions();
    void retireBakeFrame();
    void stopLightmapBake(bool cancelled);
    void invalidateLightmapSources();

    std::function<bool(bool)> _settleUiInteractions;
    bool _settlingUiInteractions = false;
    uint64_t _transformTransaction = 0;
    std::vector<std::function<void()>> _resumeTransformWriters;
    std::shared_ptr<bg2e::manipulation::GizmoAndSelectionRenderer> _overlay;
    std::shared_ptr<bg2e::manipulation::SelectionManager> _selection;
    glm::uvec2 _logicalExtent{0};
    std::function<void()> _toolsCleanup;
    std::function<void()> _libraryCaptureCleanup;
    std::function<bool()> _sceneShortcutScope;
    SceneTransformMode _sceneTransformMode = bg2e::manipulation::TransformGizmoMode::Transform;
    struct TransformKeyPress {
        uint64_t workspaceEpoch;
        bool camera;
        bool released = false;
    };
    friend class EditorUi;
    friend class ProjectTools;
    void reconcileTransformKeys();
    bool _drawingWorkspaceUi = false;
    std::unordered_map<bg2e::app::KeyEvent::Key, TransformKeyPress> _transformKeys;
    bool _spaceNavigation = false;
    std::weak_ptr<bg2e::scene::Node> _pendingTreeReveal;
    bool _showScenePanel = false;
    std::function<void()> _selectionChanged;
    std::shared_ptr<bg2e::draw::MaterialBase> _clipboard;
    void requestOpen(const std::filesystem::path& path);
    std::filesystem::path chooseSavePath();

    struct PendingIo {
        enum class Kind { Open, Save, ApplyVolume, CancelVolume, New, Export, ExportPrefab, AnalyzeResources, CleanupResources, LoadDrawable, UnloadDrawable };
        Kind kind = Kind::Open;
        std::filesystem::path path;
        bg2e::draw::DrawableResourceHandle drawable;
        uint64_t generation = 0;
        std::weak_ptr<bg2e::scene::Node> parent;
        std::vector<std::weak_ptr<bg2e::scene::Node>> targets;
        std::optional<bg2e::db::SceneCleanupPlan> resourceCleanupPlan;
        std::vector<std::shared_ptr<bg2e::draw::DrawableCache>> resourceCleanupContexts;
        bool ignoreResourceWarnings = false;
        bool batch = false;
        bool destinationConfirmed = false;
        bool saveVolume = false;
        std::shared_ptr<bg2e::json::JsonNode> schema;
        bool replacementConfirmed = false;
        std::shared_ptr<bg2e::scene::Node> candidate;
        std::shared_ptr<bg2e::scene::Scene> resourceScene;
        struct Resource {
            std::shared_ptr<bg2e::scene::Component> component;
            std::string nodeName;
        };
        std::vector<Resource> resources;
        size_t nextResource = 0;
        std::vector<std::string> resourceWarnings;
    };
    enum class NodePlacement { Viewport, PreserveLocal };

    struct NodeCreationContext {
        std::shared_ptr<bg2e::scene::Node> node;
        std::weak_ptr<bg2e::scene::Node> parent;
        uint64_t documentGeneration;
    };

    struct NodeCreation {
        std::string name;
        std::string commandLabel;
        NodePlacement placement = NodePlacement::Viewport;
        std::shared_ptr<bg2e::scene::Node> parent;
        std::function<std::shared_ptr<bg2e::scene::Node>()> factory;
        // Return an empty string on success or a diagnostic to reject the candidate.
        std::function<std::string(bg2e::scene::Node&)> configure;
        // A workspace prepares a detached draft and returns its activation step.
        std::function<std::function<void()>(NodeCreationContext)> openWorkspace;
        bool drawableResource = false;
    };

    void createSceneNode(NodeCreation creation);
    std::shared_ptr<bg2e::scene::Node> prepareSceneNode(const NodeCreation& creation,
        const std::weak_ptr<bg2e::scene::Node>& parent);

    void queueSceneCommand(std::function<std::unique_ptr<bg2e::app::Command>()> prepare,
        command::Effects effects = {.lightmapSources = true, .renderHistories = true});
    bg2e::app::CommandResult submitSceneCommand(std::unique_ptr<bg2e::app::Command> action,
        command::Effects effects = {}, command::Boundary boundary = command::Boundary::Conservative,
        command::Dispatcher::Completion completion = {});
    std::vector<std::weak_ptr<bg2e::scene::Node>> selectedSceneBranches() const;
    std::shared_ptr<command::Dispatcher> makeCommandDispatcher(uint64_t generation);
    bg2e::app::CommandResult submitNodeCommand(std::weak_ptr<bg2e::scene::Node> node,
        std::unique_ptr<bg2e::app::Command> action, command::Boundary boundary, command::Effects effects);
    void applyCommandEffects(bg2e::draw::Renderer& renderer, const command::Effects& effects);
    struct ValueEdit {
        uint64_t interaction = 0;
        uint64_t generation = 0;
        uint64_t transaction = 0;
        bool ending = false;
        bool finished = false;
        bool failed = false;
        bool cancelling = false;
    };
    std::shared_ptr<ValueEdit> _valueEdit;

    bool valueEditIntent(bg2e::ui::EditPhase phase, uint64_t interaction,
        std::function<std::unique_ptr<bg2e::app::CommandTransaction>()> prepare, std::any value);
    std::function<void()> valueEditEffects();
    bool settleEditDrafts();
    bool sceneLibraryCommandsAvailable(bool includeLibraryWorkspace = false) const;
    bool flushDocumentCommands(bool commit, bool allowFault = false);
    void sampleNavigation(bool trackChanges);
    std::weak_ptr<bg2e::scene::OrbitCameraComponent> _observedOrbit;
    glm::vec2 _observedRotation{0};
    glm::vec3 _observedCenter{0};
    float _observedDistance = 0;
    bg2e::draw::Renderer* _commandRenderer = nullptr; // Borrowed only during a safe executor callback.

    bool commandFaulted() const
    {
        return document() && document()->commands && document()->commands->history().faulted();
    }
    void initializeImports();
    void processImports();
    void startPrefabExport(std::shared_ptr<bg2e::scene::Node> source, std::filesystem::path destination);
    void startPrefabOperation(std::shared_ptr<SceneImporter::Job> job, std::shared_ptr<bg2e::scene::Node> source = {});
    bool currentPrefabJob(const SceneImporter::Job& job, bg2e::scene::Node* source);
    void cancelPrefabOperation();

    std::weak_ptr<SceneImporter::Job> _prefabJob;
    void enqueueImport(ImportRequest request);
    void setImportPaused(bool paused);
    void invalidateImports();

    SceneImporter _imports;
    ImportServer _importServer;
    ImportSettings _importSettings;
    bg2e::manipulation::SnappingPreferences _snappingPreferences;
    std::unordered_map<std::string, std::shared_ptr<command::scene::ImportRecord>> _imported;
    std::unordered_map<std::string, uint64_t> _latestImportTokens;
    bool _importPublicationPending = false;
    std::weak_ptr<SceneImporter::Job> _publishingImport;
    uint64_t _nextImportToken = 1;
    bool _importPaused = false;
    std::string _importStatus;

    struct VolumeHandleDrag {
        bg2e::geobuild::PrimitiveId operand;
        glm::mat4 initial;
        glm::mat4 latest;
        glm::mat4 proxy;
        glm::mat4 builderWorld;
        glm::dmat4 worldToBuilder;
        glm::ivec2 pointerStart;
        bg2e::geobuild::ViewportRayInput viewAtPress;
        std::optional<bg2e::geobuild::DimensionGesture> dimension;
        std::optional<double> dimensionStart;
    };
    struct VolumeCameraPose {
        glm::vec2 rotation{0};
        glm::vec3 center{0};
        float distance = 0;
        glm::mat4 transform{1};

        static VolumeCameraPose capture(bg2e::scene::OrbitCameraComponent& camera);
        void restore(bg2e::scene::OrbitCameraComponent& camera) const;
    };
    struct VolumeSession {
        uint64_t generation;
        std::weak_ptr<bg2e::scene::Node> documentRoot;
        std::shared_ptr<bg2e::scene::Node> target;
        bool newNode;
        workspaces::volume::DraftHistory history;
        bg2e::draw::DrawableResourceHandle output;
        uint64_t outputRevision;
        bg2e::manipulation::SelectionState selection;
        std::weak_ptr<bg2e::scene::OrbitCameraComponent> orbit;
        VolumeCameraPose sceneCameraPose;
        std::optional<workspaces::volume::Draft> sample;
        std::optional<bg2e::geobuild::PrimitiveId> hovered;
        std::optional<bg2e::geobuild::PrimitiveId> viewportHovered;
        std::vector<bg2e::geobuild::RegionId> selectedRegions;
        std::optional<bg2e::geobuild::RegionId> hoveredRegion;
        std::optional<bg2e::geobuild::SurfaceGroups> previewGroups;
        bool materialTool = false;
        workspaces::volume::HandleMode handleMode = workspaces::volume::HandleMode::Translate;
        bg2e::geobuild::DimensionHandle dimensionHandle = bg2e::geobuild::DimensionHandle::PositiveX;
        std::shared_ptr<workspaces::volume::OperandHandles> handles;
        std::optional<VolumeHandleDrag> handleDrag;
        workspaces::volume::ViewportGesture gesture;
        workspaces::volume::OperandCycle cycle;
        std::optional<glm::ivec2> pointer;
        std::optional<bg2e::geobuild::ViewportRayInput> hoverInput;
        std::uint64_t hoverRevision = 0;
        std::shared_ptr<const bg2e::geobuild::OperandRevision> previewOperands;
        std::shared_ptr<const bg2e::geobuild::LogicalRegions> previewRegions;
        uint64_t draftRevision = 1;
        uint64_t previewRevision = 0;
        uint64_t previewOverlayEpoch = 0;
        std::chrono::steady_clock::time_point lastPreview;
        std::string previewStatus;
        std::string viewStatus;
    };
    std::optional<VolumeSession> _volume;
    std::function<void(bool)> _volumeWorkspaceChanged;
    std::function<bool()> _settleVolumeTransform;
    uint64_t _workspaceInputEpoch = 0;
    std::function<void()> prepareVolumeEntry(std::shared_ptr<bg2e::scene::Node> node, bool newNode);
    void endVolumeSession();
    void captureVolumeCamera(VolumeSession& session);
    void finishVolumePublication(const PendingIo& operation);
    void refreshVolumePreview();
    void recordVolumeMaterials(bg2e::geobuild::SurfaceGroups groups);
    void stepVolumeHistory(bool redo);
    void volumeMouseDown(int button, int x, int y);
    void volumeMouseMove(int x, int y);
    void volumeMouseUp(int button, int x, int y, bool additive);
    void cancelVolumeGesture();
    void describeVolumeHandles();
    bool beginVolumeHandle(glm::ivec2 position);
    void moveVolumeHandle(glm::ivec2 position);
    void endVolumeHandle(bool cancel);
    void updateVolumePointer(glm::ivec2 position, bool click, bool additive = false);
    std::optional<bg2e::geobuild::ViewportRayInput> volumeViewportInput(glm::ivec2 position);
    std::optional<double> volumeOcclusionDistance(const bg2e::geobuild::ViewportRayInput& input);
    std::shared_ptr<workspaces::volume::PreviewOverlay> _volumeOverlay;

    bool workspaceTransitionIdle() const;
    bool startSimulation();
    void stopSimulation();
    void restoreSimulationDocument();
    void releaseSimulation();
    std::unique_ptr<SimulationSession> _simulation;
    std::function<void()> _simulationStopped;
    std::function<void(SimulationSession&)> _previewAction;
    std::string _previewMessage;
    std::string _simulationError;

    void setLibraryWorkspaceActive(bool active);
    void processWorkspaceTransition();
    struct WorkspaceTransition {
        uint64_t generation;
        PrepareWorkspace prepare;
        command::WorkspaceHistory history;
    };
    std::optional<WorkspaceTransition> _workspaceTransition;
    bool _libraryWorkspaceActive = false;
    bool _sceneTransformManipulation = true;

    void processDocumentIo();
    void refreshDrawableBrowser() noexcept;
    void queueDrawableCommand(std::function<std::unique_ptr<bg2e::app::Command>()> prepare, bool revealSelection = false);
    bool saveBeforeReplace();
    bool _preparing = false;
    bool _exportInProgress = false;
    bool _closeAfterExport = false;
    bool _asyncLoadInProgress = false;
    bool _sceneResourceLoad = false;
    bool _resumeAfterResourceLoad = false;
    void finishSceneResourceLoad();
    bg2e::ui::Loader _sceneLoader;
    bool _quitPending = false;
    bool _quitConfirmed = false;
    std::function<void()> _quit;
    std::optional<PendingIo> _pendingIo;
    bg2e::ui::DrawableBrowserSnapshot _drawableBrowser;
    bg2e::draw::DrawableResourceHandle _lastLoadedDrawable;
    std::optional<bg2e::db::SceneResourceAnalysis> _resourceAnalysis;
    std::vector<std::weak_ptr<bg2e::draw::DrawableCache>> _resourceAnalysisContexts;
    bg2e::app::CommandDocumentState _resourceAnalysisState;
    uint64_t _resourceAnalysisGeneration = 0;
    std::filesystem::path _resourceAnalysisSavePath;
    std::string _status;
    std::string _lastEnvironmentError;
    std::string _viewpointStatus;

    bg2e::scene::DrawableResourceRetention _bakeResourceUses;
    std::shared_ptr<bg2e::bake::IntegratedBakerContext> _bakeContext;
    std::shared_ptr<bg2e::scene::Scene> _bakeScene;
    std::string _bakeWarning;
    std::shared_ptr<bg2e::bake::IntegratedLightmapBaker> _baker;
    struct BakeSubmission {
        uint32_t slot = 0;
        uint64_t serial = 0;
    };
    std::optional<BakeSubmission> _bakeSubmission;
    std::weak_ptr<bg2e::scene::Node> _bakeTarget;
    struct BakeTarget {
        std::weak_ptr<bg2e::scene::Node> node;
        std::shared_ptr<bg2e::scene::DrawableRenderComponent> renderable;
        std::shared_ptr<const void> resourceIdentity;
        uint64_t geometryVersion = 0;
        std::shared_ptr<bg2e::scene::Node> snapshot;
        std::optional<bg2e::bake::LightmapResult> result;
        std::optional<bg2e::bake::LightmapPixels> pixels;
    };
    std::vector<BakeTarget> _bakeTargets;
    size_t _bakeTargetIndex = 0;
    bg2e::bake::LightmapSettings _bakeSettings;
    uint64_t _bakeDocumentGeneration = 0;
    uint64_t _bakeJobToken = 0;
    bg2e::app::CommandDocumentState _bakeSourceState;
    bool _bakeApplyQueued = false;
    bool _wasContinuousRendering = false;

    std::shared_ptr<StageScene> _stage;
    bg2e::scene::InputVisitor _input;
};

}
