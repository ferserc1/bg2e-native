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

#include "AppDelegate.hpp"
#include "workspaces/volume/VolumeMaterials.hpp"
#include "workspaces/volume/VolumePublication.hpp"

#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/db/scene_save_dialog.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>

#include <algorithm>
#include <cctype>

namespace bg2e_composer {

bool AppDelegate::volumeSessionActive() const
{
    const auto* doc = document();
    return _volume && doc && doc->generation == _volume->generation && doc->root == _volume->documentRoot.lock() &&
        (_volume->newNode || _stage->contains(_volume->target.get()));
}

const workspaces::volume::Draft* AppDelegate::volumeDraft() const
{
    if (!volumeSessionActive())
    {
        return nullptr;
    }
    return _volume->sample ? &*_volume->sample : &_volume->history.current();
}

glm::mat4 AppDelegate::volumeWorldMatrix() const
{
    if (!volumeSessionActive())
    {
        return glm::mat4(1.0f);
    }
    const auto world = _volume->target->worldMatrix();
    return _volume->newNode ? document()->root->worldMatrix() * world : world;
}

std::string AppDelegate::volumePreviewStatus() const
{
    if (!volumeSessionActive())
    {
        return {};
    }
    return _volume->previewStatus;
}

bool AppDelegate::volumePrimitiveEditAvailable() const
{
    const auto* draft = volumeDraft();
    return draft && !_pendingIo && !_workspaceTransition && !_volume->handleDrag && !_volume->materialTool &&
        draft->activeOperand && draft->recipe.find(*draft->activeOperand);
}

void AppDelegate::centerVolume()
{
    if (!volumePrimitiveEditAvailable() || !volumeGroupsAvailable())
    {
        return;
    }
    const auto geometry = _volume->previewRegions->geometry;
    editVolumeDraft([&](auto& draft)
    {
        return workspaces::volume::centerRecipe(draft.recipe, *geometry);
    });
}

bool AppDelegate::editVolumeDraft(const std::function<bool(workspaces::volume::Draft&)>& edit)
{
    if (!volumeSessionActive() || _volume->handleDrag || !edit)
    {
        return false;
    }
    auto draft = _volume->history.current();
    if (!edit(draft))
    {
        return false;
    }
    const bool geometryChanged = _volume->sample ||
        !workspaces::volume::sameGeometry(_volume->history.current().recipe, draft.recipe);
    _volume->history.record(std::move(draft));
    _volume->sample.reset();
    if (geometryChanged)
    {
        ++_volume->draftRevision;
    }
    requestSceneFrame();
    return true;
}

namespace {

std::string_view trimMaterialName(std::string_view name)
{
    const auto first = name.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
    {
        return {};
    }
    return name.substr(first, name.find_last_not_of(" \t\r\n") - first + 1);
}

bool sameMaterialName(std::string_view a, std::string_view b)
{
    return std::ranges::equal(trimMaterialName(a), trimMaterialName(b), [](unsigned char x, unsigned char y)
    {
        return std::tolower(x) == std::tolower(y);
    });
}

}

bool AppDelegate::volumeMaterialNameAvailable(std::string_view name) const
{
    return volumeGroupsAvailable() && !trimMaterialName(name).empty() && !sameMaterialName(name, "Default material") &&
        std::ranges::none_of(_volume->previewGroups->groups(), [&](const auto& group)
        {
            return sameMaterialName(name, group.label);
        });
}

void AppDelegate::recordVolumeMaterials(bg2e::geobuild::SurfaceGroups groups)
{
    workspaces::volume::removeUnusedMaterials(groups);
    auto draft = _volume->history.current();
    draft.groups = groups.save(draft.recipe);
    _volume->history.record(std::move(draft));
    _volume->previewGroups = std::move(groups);
    requestSceneFrame();
}

bool AppDelegate::createAndApplyVolumeMaterial(std::string name)
{
    if (!volumeMaterialTool() || !selectedVolumeSurfaceCount() || !volumeMaterialNameAvailable(name))
    {
        return false;
    }
    auto groups = *_volume->previewGroups;
    const auto group = groups.createGroup(std::string(trimMaterialName(name)));
    if (!group || !groups.assign(groups.revision(), _volume->selectedRegions, group))
    {
        return false;
    }
    recordVolumeMaterials(std::move(groups));
    return true;
}

bool AppDelegate::applyVolumeMaterial(std::optional<bg2e::geobuild::GroupId> group)
{
    if (!volumeMaterialTool() || !selectedVolumeSurfaceCount())
    {
        return false;
    }
    auto groups = *_volume->previewGroups;
    const auto& selection = _volume->selectedRegions;
    if (std::ranges::all_of(selection, [&](auto region) { return groups.assignments()[region] == group; }) ||
        !groups.assign(groups.revision(), selection, group))
    {
        return false;
    }
    recordVolumeMaterials(std::move(groups));
    return true;
}

void AppDelegate::selectVolumeOperand(bg2e::geobuild::PrimitiveId id)
{
    if (volumeSessionActive() && !_volume->handleDrag && _volume->history.current().recipe.find(id))
    {
        _volume->history.select(id);
        requestSceneFrame();
    }
}

void AppDelegate::hoverVolumeOperand(std::optional<bg2e::geobuild::PrimitiveId> id)
{
    if (volumeSessionActive() && _volume->hovered != id)
    {
        _volume->hovered = id;
        requestSceneFrame();
    }
}

bool AppDelegate::editVolumeTransform(bg2e::ui::EditPhase phase, bg2e::geobuild::PrimitiveId id,
    const glm::mat4& transform)
{
    using bg2e::ui::EditPhase;
    if (!volumeSessionActive())
    {
        return false;
    }
    if (phase == EditPhase::Cancel)
    {
        if (_volume->sample)
        {
            _volume->sample.reset();
            ++_volume->draftRevision;
            requestSceneFrame();
        }
        return true;
    }

    const auto& baseline = _volume->history.current();
    const auto* operand = baseline.recipe.find(id);
    if (!operand || baseline.activeOperand != id)
    {
        return false;
    }
    if (phase == EditPhase::Begin)
    {
        return true;
    }
    auto next = operand->primitive;
    next.localTransform = transform;
    if (phase == EditPhase::Commit)
    {
        if (transform == operand->primitive.localTransform)
        {
            return editVolumeTransform(EditPhase::Cancel, id, transform);
        }
        return editVolumeDraft([&](auto& draft) { return draft.recipe.replace(id, std::move(next)); });
    }

    auto sample = baseline;
    if (!sample.recipe.replace(id, std::move(next)))
    {
        return false;
    }
    _volume->sample = std::move(sample);
    ++_volume->draftRevision;
    requestSceneFrame();
    return true;
}

void AppDelegate::stepVolumeHistory(bool redo)
{
    if (!volumeSessionActive())
    {
        return;
    }
    if (_volume->handleDrag)
    {
        endVolumeHandle(true);
    }
    const bool sampling = _volume->sample.has_value();
    _volume->sample.reset();
    const auto& previous = _volume->history.current().recipe;
    const bool stepped = _volume->history.step(redo);
    if (!stepped && !sampling)
    {
        return;
    }
    const auto& draft = _volume->history.current();
    if (!sampling && workspaces::volume::sameGeometry(previous, draft.recipe) && volumeGroupsAvailable())
    {
        _volume->previewGroups = bg2e::geobuild::SurfaceGroups::restore(_volume->previewRegions, draft.recipe, draft.groups);
    }
    else
    {
        ++_volume->draftRevision;
    }
    requestSceneFrame();
}

void AppDelegate::refreshVolumePreview()
{
    if (!volumeSessionActive() || !_volumeOverlay->ready())
    {
        return;
    }

    if (_volume->previewOverlayEpoch != _volumeOverlay->epoch())
    {
        if (_volume->handleDrag)
        {
            endVolumeHandle(true);
        }
        _volume->handles.reset();
    }
    const auto* draft = volumeDraft();
    const auto world = volumeWorldMatrix();
    const auto now = std::chrono::steady_clock::now();
    const bool reattached = _volume->previewOverlayEpoch != _volumeOverlay->epoch();
    const bool revisionChanged = _volume->previewRevision != _volume->draftRevision;
    const bool sampledTooSoon = _volume->sample && now - _volume->lastPreview < std::chrono::milliseconds(33);
    if (reattached || (revisionChanged && !sampledTooSoon))
    {
        const auto requested = _volume->draftRevision;
        _volume->selectedRegions.clear();
        _volume->hoveredRegion.reset();
        _volume->hoverInput.reset();
        _volume->previewGroups.reset();
        auto reusable = _volume->previewOperands &&
            workspaces::volume::sameGeometry(_volume->previewOperands->recipe(), draft->recipe) ?
            _volume->previewRegions : nullptr;
        _volume->previewRegions.reset();
        _volume->previewOperands.reset();
        try
        {
            auto operands = std::make_shared<const bg2e::geobuild::OperandRevision>(draft->recipe);
            const auto evaluated = reusable ? bg2e::geobuild::EvaluationResult{reusable->geometry} :
                bg2e::geobuild::evaluate(draft->recipe);
            if (const auto* failure = std::get_if<bg2e::geobuild::EvaluationError>(&evaluated))
            {
                _volumeOverlay->replace(*operands, nullptr);
                _volume->previewStatus = "Preview error (operand " + std::to_string(failure->operandId) + "): " + failure->message;
            }
            else
            {
                auto geometry = std::get<std::shared_ptr<const bg2e::geobuild::EvaluatedGeometry>>(evaluated);
                auto regions = reusable ? reusable : bg2e::geobuild::extractLogicalRegions(geometry);
                if (!_volume->sample)
                {
                    _volume->previewGroups = bg2e::geobuild::SurfaceGroups::restore(regions, draft->recipe, draft->groups);
                }
                _volumeOverlay->replace(*operands, geometry.get());
                _volume->previewStatus = geometry->indices.empty() ? "Empty result" : "";
                _volume->previewRegions = std::move(regions);
            }
            _volume->previewOperands = std::move(operands);
        }
        catch (const std::exception& error)
        {
            _volume->previewGroups.reset();
            _volumeOverlay->clear();
            _volume->previewStatus = std::string("Preview error: ") + error.what();
        }
        _volume->previewRevision = requested;
        _volume->previewOverlayEpoch = _volumeOverlay->epoch();
        _volume->lastPreview = std::chrono::steady_clock::now();
    }

    if (auto* deferred = dynamic_cast<bg2e::draw::RendererDeferred*>(renderer()))
    {
        const auto* builder = _volume->target->getComponent<bg2e::scene::GeometryBuilderComponent>();
        const auto* owner = _volume->previewRegions && builder ? builder->outputOwner() : nullptr;
        std::weak_ptr<const bg2e::scene::DrawableRenderComponent> hidden;
        if (owner)
        {
            hidden = std::static_pointer_cast<const bg2e::scene::DrawableRenderComponent>(owner->shared_from_this());
        }
        deferred->excludeEditorDrawable(std::move(hidden));
    }
    if (_volume->materialTool && !volumeGroupsAvailable())
    {
        _volume->materialTool = false;
        clearVolumeViewportHover();
    }
    describeVolumeHandles();
    if (_volume->pointer && !_volume->gesture.active() && !_volume->handleDrag)
    {
        updateVolumePointer(*_volume->pointer, false);
    }
    _volumeOverlay->describe(world, draft->activeOperand,
        _volume->hovered ? _volume->hovered : _volume->viewportHovered);
    const auto* camera = _stage->camera();
    try
    {
        _volumeOverlay->describeGroups(_volume->materialTool, _volume->previewGroups ? &*_volume->previewGroups : nullptr,
            _volume->selectedRegions, _volume->hoveredRegion, camera ? camera->viewMatrix() : glm::mat4(1),
            camera ? camera->projectionMatrix() : glm::mat4(1));
    }
    catch (const std::exception& error)
    {
        _volume->materialTool = false;
        _volumeOverlay->describeGroups(false, nullptr, {}, {}, glm::mat4(1), glm::mat4(1));
        _volume->previewStatus = std::string("Group preview error: ") + error.what();
    }
}

bool AppDelegate::volumeEntryAvailable() const
{
    return !_volume && !_workspaceTransition && !lightmapBakeActive() && workspaceTransitionIdle();
}

bool AppDelegate::canEditVolume(bg2e::scene::Node* node) const
{
    if (!node || !volumeEntryAvailable() || !_stage->contains(node))
    {
        return false;
    }
    auto* builder = node->getComponent<bg2e::scene::GeometryBuilderComponent>();
    return builder && builder->recipeDiagnostic().empty();
}

void AppDelegate::beginNewVolume()
{
    queueVolumeEntry({}, true);
}

void AppDelegate::editVolume(std::weak_ptr<bg2e::scene::Node> target)
{
    queueVolumeEntry(std::move(target), false);
}

void AppDelegate::queueVolumeEntry(std::weak_ptr<bg2e::scene::Node> target, bool newNode)
{
    const auto selected = target.lock();
    if (!(newNode ? volumeEntryAvailable() : canEditVolume(selected.get())))
    {
        return;
    }
    const auto weak = weak_from_this();
    queueWorkspaceTransition([weak, target, newNode]() -> std::function<void()>
    {
        const auto self = weak.lock();
        auto node = target.lock();
        if (!self || !(newNode ? self->volumeEntryAvailable() : self->canEditVolume(node.get())))
        {
            return {};
        }
        workspaces::volume::Draft draft;
        bg2e::draw::DrawableResourceHandle output;
        if (newNode)
        {
            // Preview the same placement that will be published. Keep the node
            // detached until the draft is applied or successfully saved.
            node = std::make_shared<bg2e::scene::Node>("Volume");
            node->addComponent(std::make_shared<bg2e::scene::TransformComponent>());
            node->addComponent(std::make_shared<bg2e::scene::GeometryBuilderComponent>());
            try
            {
                self->_stage->placeNewNode(*node, *self->document()->root);
            }
            catch (const std::invalid_argument&)
            {
                return {};
            }
            draft.activeOperand = draft.recipe.add({.label = "Cube"});
        }
        else
        {
            const auto* builder = node->getComponent<bg2e::scene::GeometryBuilderComponent>();
            draft.destination = builder->destination();
            draft.collision = builder->collision();
            draft.recipe = builder->recipe();
            draft.groups = builder->surfaceGroups();
            if (!draft.recipe.operands().empty())
            {
                draft.activeOperand = draft.recipe.operands().front().id;
            }
            if (const auto* owner = builder->outputOwner())
            {
                output = owner->resourceHandle();
            }
        }
        VolumeSession session{self->document()->generation, self->document()->root, node, newNode,
            workspaces::volume::DraftHistory(std::move(draft)), output,
            output.geometryRevision(), self->_selection->captureSelection()};
        return [self, session = std::move(session)]() mutable
        {
            self->captureVolumeCamera(session);
            self->_volume.emplace(std::move(session));
            ++self->_workspaceInputEpoch;
            self->_spaceNavigation = false;
            self->_selection->deselect();
            self->sampleNavigation(false);
            if (self->_volumeWorkspaceChanged)
            {
                self->_volumeWorkspaceChanged(true);
            }
        };
    }, command::WorkspaceHistory::Preserve);
}

AppDelegate::VolumeCameraPose AppDelegate::VolumeCameraPose::capture(bg2e::scene::OrbitCameraComponent& camera)
{
    const auto* transform = camera.ownerNode()->transform();
    return {camera.rotation(), camera.center(), camera.distance(), transform ? transform->matrix() : glm::mat4(1)};
}

void AppDelegate::VolumeCameraPose::restore(bg2e::scene::OrbitCameraComponent& camera) const
{
    camera.cancelInput();
    camera.setRotation(rotation);
    camera.setCenter(center);
    camera.setDistance(distance);
    if (auto* component = camera.ownerNode()->transform())
    {
        component->setMatrix(transform);
    }
}

void AppDelegate::captureVolumeCamera(VolumeSession& session)
{
    if (auto* camera = _stage->orbitCamera())
    {
        session.orbit = std::static_pointer_cast<bg2e::scene::OrbitCameraComponent>(camera->shared_from_this());
        session.sceneCameraPose = VolumeCameraPose::capture(*camera);
        camera->cancelInput();
    }
}

bool AppDelegate::volumePublicationAvailable() const
{
    return volumeSessionActive() && !_workspaceTransition && !lightmapBakeActive() && workspaceTransitionIdle();
}

void AppDelegate::applyVolume()
{
    if (!volumePublicationAvailable())
    {
        return;
    }
    PendingIo operation;
    operation.kind = PendingIo::Kind::ApplyVolume;
    operation.generation = document()->generation;
    _pendingIo = std::move(operation);
    requestSceneFrame();
}

void AppDelegate::finishVolumePublication(const PendingIo& operation)
{
    using namespace bg2e;
    using namespace workspaces::volume;
    const bool saving = operation.kind == PendingIo::Kind::Save;
    if (!volumePublicationAvailable() || document()->generation != operation.generation)
    {
        throw std::runtime_error("The Volume draft requires an idle document");
    }

    std::filesystem::path path;
    if (saving)
    {
        const auto target = db::inspectSceneSaveTarget(operation.path);
        const bool current = !target.pathChanged && target.path == document()->savePath;
        path = db::confirmSceneSavePath(operation.path, db::SceneSavePathSource::Direct, db::SceneArtifactType::Scene,
            operation.destinationConfirmed || current ? db::SceneOverwritePolicy::Allow : db::SceneOverwritePolicy::Confirm);
        if (path.empty())
        {
            return;
        }
    }

    const bool settled = flushDocumentCommands(true, false);
    // Escape or a native dialog may dispatch Cancel while commands settle.
    if (_pendingIo && _pendingIo->kind == PendingIo::Kind::CancelVolume)
    {
        return;
    }
    if (!settled || !volumePublicationAvailable())
    {
        throw std::runtime_error("The Volume draft could not reach a safe publication boundary");
    }
    endVolumeHandle(false);
    if ((_settleVolumeTransform && !_settleVolumeTransform()) || _volume->sample)
    {
        throw std::runtime_error("The active Volume transform could not be committed");
    }
    cancelVolumeGesture();

    auto& session = *_volume;
    auto* builder = session.target->getComponent<scene::GeometryBuilderComponent>();
    if (!builder)
    {
        throw std::runtime_error("The Geometry Builder component changed during editing");
    }
    const auto outputHandle = [&]
    {
        const auto* owner = builder->outputOwner();
        return owner ? owner->resourceHandle() : draw::DrawableResourceHandle{};
    };
    if (const auto current = outputHandle(); current != session.output || current.geometryRevision() != session.outputRevision)
    {
        throw std::runtime_error("The published Drawable changed during Volume editing");
    }

    const bool changed = session.newNode || !session.history.atBaseline();
    if (session.newNode)
    {
        _stage->prepareTools(session.target);
    }
    std::optional<DraftHistory> savedHistory;
    const auto save = [&]
    {
        auto savedDraft = session.history.current();
        savedDraft.groups = builder->surfaceGroups();
        savedHistory.emplace(std::move(savedDraft));
        const auto saveScene = [&]
        {
            return changed ? _stage->saveVolumeSnapshot(path) : _stage->save(path, true);
        };
        const auto camera = session.orbit.lock();
        if (!camera || camera.get() != _stage->orbitCamera())
        {
            return saveScene();
        }
        // Serialize the authored camera even though the Volume viewport stays open.
        struct RestoreVolumeView {
            scene::OrbitCameraComponent& camera;
            VolumeCameraPose pose;

            ~RestoreVolumeView()
            {
                pose.restore(camera);
            }
        } restoreView{*camera, VolumeCameraPose::capture(*camera)};
        session.sceneCameraPose.restore(*camera);
        return saveScene();
    };

    bool success = false;
    try
    {
        success = changed ? publishDraft(*document()->root, session.target, session.newNode, session.history.current(),
            *_engine, saving ? std::function<bool()>(save) : std::function<bool()>{}, [&]
            {
                document()->commands->history().reportExternalFault();
                _stage->synchronizeDirty();
            }, session.previewOperands && sameGeometry(session.previewOperands->recipe(), session.history.current().recipe) ?
                session.previewRegions : nullptr,
            document()->commands.get()) : !saving || save();
    }
    catch (...)
    {
        if (!commandFaulted())
        {
            session.outputRevision = session.output.geometryRevision();
        }
        throw;
    }
    if (!success)
    {
        session.outputRevision = session.output.geometryRevision();
        _status = "Scene save incomplete or cancelled; Volume draft retained";
        requestSceneFrame();
        return;
    }

    session.newNode = false;
    _stage->synchronizeDirty();
    if (saving)
    {
        session.history = std::move(*savedHistory);
        session.output = outputHandle();
        session.outputRevision = session.output.geometryRevision();
        _resourceAnalysis.reset();
        sampleNavigation(false);
        _status = "Saved " + document()->savePath.filename().string();
    }
    else
    {
        if (changed)
        {
            _resourceAnalysis.reset();
            invalidateLightmapSources();
        }
        endVolumeSession();
        _status = "Volume applied";
    }
    requestSceneFrame();
}

void AppDelegate::cancelVolume()
{
    if (!volumeSessionActive())
    {
        return;
    }
    // A Cancel requested before publication runs supersedes that publication.
    // Leave unrelated document operations in their own IO slot.
    if (_pendingIo && _pendingIo->kind != PendingIo::Kind::ApplyVolume &&
        _pendingIo->kind != PendingIo::Kind::CancelVolume && !_pendingIo->saveVolume)
    {
        return;
    }
    PendingIo operation;
    operation.kind = PendingIo::Kind::CancelVolume;
    operation.generation = document()->generation;
    _pendingIo = std::move(operation);
    requestSceneFrame();
}

void AppDelegate::endVolumeSession()
{
    if (!_volume)
    {
        return;
    }
    const auto* doc = document();
    const bool currentDocument = doc && doc->generation == _volume->generation &&
        doc->root == _volume->documentRoot.lock();
    if (currentDocument && _volume->handleDrag)
    {
        endVolumeHandle(true);
    }
    auto session = std::exchange(_volume, std::nullopt);
    if (!_sceneTransformMode)
    {
        _sceneTransformMode = bg2e::manipulation::TransformGizmoMode::Transform;
    }
    _volumeOverlay->setHandles({});
    _volumeOverlay->clear();
    if (auto* deferred = dynamic_cast<bg2e::draw::RendererDeferred*>(renderer()))
    {
        deferred->excludeEditorDrawable({});
    }
    ++_workspaceInputEpoch;
    _spaceNavigation = false;
    if (currentDocument)
    {
        if (const auto camera = session->orbit.lock(); camera && camera.get() == _stage->orbitCamera())
        {
            session->sceneCameraPose.restore(*camera);
        }
        if (!session->newNode && _stage->contains(session->target.get()))
        {
            _selection->addNodeToSelection(session->target.get());
        }
        else
        {
            _selection->restoreSelection(session->selection, [this](auto* node)
            {
                return _stage->contains(node) || node == _stage->fillLightNode().get();
            });
        }
        sampleNavigation(false);
    }
    if (_volumeWorkspaceChanged)
    {
        _volumeWorkspaceChanged(false);
    }
    requestSceneFrame();
}

}
