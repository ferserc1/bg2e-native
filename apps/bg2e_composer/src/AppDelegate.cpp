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

#include <bg2e/app/FileDialog.hpp>
#include <bg2e/app/Keyboard.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/app/PreferencesStore.hpp>
#include <bg2e/db/scene_save_dialog.hpp>
#include <bg2e/app/MessageBox.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/draw/pipeline/SMAAProcessor.hpp>
#include <bg2e/utils/ViewpointAnalyzer.hpp>

#include <algorithm>
#include <exception>
#include <iterator>
#include <utility>
#include <bg2e/manipulation/GizmoComponent.hpp>

namespace bg2e_composer {

AppDelegate::AppDelegate()
    : AppDelegate(std::make_shared<bg2e::manipulation::GizmoAndSelectionRenderer>(),
        std::make_shared<workspaces::volume::PreviewOverlay>())
{
}

AppDelegate::AppDelegate(std::shared_ptr<bg2e::manipulation::GizmoAndSelectionRenderer> overlay,
    std::shared_ptr<workspaces::volume::PreviewOverlay> volumeOverlay)
    : DefaultRenderLoopDelegate(std::make_unique<bg2e::draw::RendererDeferred>(), configuration(overlay, volumeOverlay)),
      _overlay(std::move(overlay)),
      _snappingPreferences(bg2e::app::PreferencesStore::instance().preferences("draw.bg2e_composer.snapping")),
      _volumeOverlay(std::move(volumeOverlay))
{
    _input.setIgnoreDisabled(true);
    _overlay->setCollidersEnabled(true);
    setContinuousRendering(true);
}

bg2e::draw::RendererConfiguration AppDelegate::configuration(
    const std::shared_ptr<bg2e::manipulation::GizmoAndSelectionRenderer>& overlay,
    const std::shared_ptr<workspaces::volume::PreviewOverlay>& volumeOverlay)
{
    bg2e::draw::RendererConfiguration result;
    result.overlays.push_back(overlay);
    result.overlays.push_back(volumeOverlay);
    result.resolution = std::make_shared<bg2e::draw::ResolutionSettings>();
    // Let the renderer retain the native backend upscaler, initially disabled.
    result.finalProcessor = std::make_shared<bg2e::draw::pipeline::SMAAProcessor>();
    return result;
}

std::shared_ptr<bg2e::scene::Node> AppDelegate::createScene()
{
    _stage = std::make_shared<StageScene>(_engine);
    auto root = _stage->create(makeCommandDispatcher(1));
    _selection = std::make_shared<bg2e::manipulation::SelectionManager>(_engine);
    _selection->init();
    const auto weak = weak_from_this();
    _selection->onSelect([weak]
    {
        auto owner = weak.lock();
        if (!owner)
        {
            return;
        }
        if (owner->_selectionChanged)
        {
            owner->_selectionChanged();
        }
        owner->synchronizeSceneTransformGizmo();
    });
    _selection->onPickRequested([weak](bg2e::manipulation::SelectionItem item, bool additive)
    {
        if (auto owner = weak.lock())
        {
            const auto picked = item;
            owner->selectPickedItem(std::move(item), additive, [weak, picked](auto result)
            {
                auto owner = weak.lock();
                if (!owner || !result.accepted())
                {
                    return;
                }
                owner->_pendingTreeReveal.reset();
                owner->_showScenePanel = false;
                auto node = picked.node.lock();
                if (!node)
                {
                    return;
                }
                const auto drawable = picked.lockRenderable();
                const bool selected = picked.kind == bg2e::manipulation::PickKind::Drawable
                    ? owner->_selection->isSelected(node.get(), drawable.get(), picked.submesh)
                    : owner->_selection->isSelected(node.get());
                if (selected)
                {
                    owner->_pendingTreeReveal = node;
                }
            });
        }
    });
    initializeTransformInteractions();
    initializeImports();
    sampleNavigation(false);
    try
    {
        requestOpen(bg2e::scene::Scene::defaultEditScenePath());
    }
    catch (const std::exception& error)
    {
        _status = error.what();
        bg2e::app::MessageBox::showError("Cannot open startup scene", _status);
    }
    return root;
}

void AppDelegate::setLogicalExtent(uint32_t width, uint32_t height)
{
    _logicalExtent = {width, height};
}

glm::ivec2 AppDelegate::inputPosition(int x, int y) const
{
    if (_stage && _stage->camera() && _logicalExtent.x && _logicalExtent.y)
    {
        const auto viewport = _stage->camera()->projection()->viewport();
        return {int(x * viewport.width / _logicalExtent.x), int(y * viewport.height / _logicalExtent.y)};
    }
    return {x, y};
}

void AppDelegate::queueInput(std::function<void()> event)
{
    if (_simulation || _imports.busy() || sceneLoading() || commandFaulted())
    {
        return;
    }
    const auto generation = document() ? document()->generation : 0;
    const auto inputEpoch = _workspaceInputEpoch;
    // Preserve input/command ordering at the pre-acquisition boundary without
    // draining GPU submissions for CPU navigation or a no-op event. Picking and
    // resource-changing commands synchronize their own resource users.
    enqueueCpuValueUpdate(rendererGeneration(), [this, weak = weak_from_this(), generation, inputEpoch, event = std::move(event)](auto&)
    {
        auto owner = weak.lock();
        if (!owner)
        {
            return;
        }
        if (!document() || document()->generation != generation || inputEpoch != _workspaceInputEpoch || commandFaulted())
        {
            return;
        }
        const bool manipulating = _selection && _selection->sceneInputBlocked();
        const auto* orbit = _stage->orbitCamera();
        const auto beforeRotation = orbit ? orbit->rotation() : glm::vec2(0);
        const auto beforeCenter = orbit ? orbit->center() : glm::vec3(0);
        const auto beforeDistance = orbit ? orbit->distance() : 0.0f;
        try
        {
            _stage->camera()->update(0);
            event(); // All picking/manipulation runs before command acquisition.
        }
        catch (const std::exception& error)
        {
            _status = error.what();
        }
        if (manipulating)
        {
            invalidateLightmapSources();
            // The supervised gizmo transaction owns document state/history.
        }
        else if (!_volume && orbit && (orbit->rotation() != beforeRotation ||
            orbit->center() != beforeCenter || orbit->distance() != beforeDistance))
        {
            invalidateLightmapSources();
            _stage->markModified(bg2e::app::CommandCompatibility::Preserve);
        }
        sampleNavigation(false);
    });
}

namespace {

using bg2e::app::KeyEvent;

constexpr KeyEvent::Key TransformKeys[] = {
    KeyEvent::KeyQ, KeyEvent::KeyW, KeyEvent::KeyE, KeyEvent::KeyR, KeyEvent::KeyT
};

}

bool AppDelegate::acceptTransformAction(KeyEvent::Key key)
{
    // Menu clicks share the action with the shortcut, but only keyboard
    // activation must consume a matching viewport key press.
    if (_drawingWorkspaceUi)
    {
        return true;
    }
    const auto press = _transformKeys.find(key);
    if (press == _transformKeys.end() || !press->second.released)
    {
        return false;
    }
    const auto input = _transformKeys.extract(press).mapped();
    return !input.camera && input.workspaceEpoch == _workspaceInputEpoch;
}

void AppDelegate::reconcileTransformKeys()
{
    // ImGui can capture a release after the viewport received the press. Clear
    // the camera input in that case, without dispatching a tool shortcut.
    const auto* keyboard = SDL_GetKeyboardState(nullptr);
    if (_spaceNavigation && !keyboard[SDL_SCANCODE_SPACE])
    {
        keyUp(KeyEvent(KeyEvent::KeySpace));
    }
    for (const auto key : TransformKeys)
    {
        const auto press = _transformKeys.find(key);
        if (press == _transformKeys.end())
        {
            continue;
        }
        const auto symbol = static_cast<SDL_Keycode>(key - KeyEvent::KeyA + SDLK_a);
        if (!keyboard[SDL_GetScancodeFromKey(symbol)])
        {
            if (!press->second.released)
            {
                keyUp(KeyEvent(key));
            }
            _transformKeys.erase(press);
        }
    }
}

void AppDelegate::keyDown(const bg2e::app::KeyEvent& keyEvent)
{
    if (_simulation)
    {
        _simulation->keyDown(keyEvent);
        return;
    }
    // Capture modifiers before deferring input: they may have been released by
    // the time the graphics queue runs. Editor shortcuts must not also fly the
    // camera (notably Ctrl/Cmd+S followed by its queued key-up after saving).
    if (keyEvent.key() != bg2e::app::KeyEvent::KeyEscape &&
        (bg2e::app::Keyboard::controlPressed() || bg2e::app::Keyboard::superPressed()))
    {
        return;
    }
    if (keyEvent.key() == bg2e::app::KeyEvent::KeyEscape &&
        _sceneShortcutScope && !_sceneShortcutScope())
    {
        return;
    }
    const auto key = keyEvent.key();
    if (key == KeyEvent::KeySpace)
    {
        _spaceNavigation = true;
    }
    if (std::ranges::find(TransformKeys, key) != std::end(TransformKeys))
    {
        // Keep the tool or camera route chosen on key-down through repeats
        // and release, since workspace shortcuts run on key-up.
        const auto press = _transformKeys.find(key);
        if (press != _transformKeys.end() && !press->second.released &&
            press->second.workspaceEpoch == _workspaceInputEpoch)
        {
            return;
        }
        const bool camera = key == KeyEvent::KeyQ ? _spaceNavigation || _libraryWorkspaceActive || _volume :
            _spaceNavigation && (key == KeyEvent::KeyW || key == KeyEvent::KeyE);
        if (!camera && (bg2e::app::Keyboard::shiftPressed() || bg2e::app::Keyboard::altPressed()))
        {
            _transformKeys.erase(key);
            return;
        }
        _transformKeys.insert_or_assign(key, TransformKeyPress{_workspaceInputEpoch, camera});
        if (!camera)
        {
            return;
        }
    }
    queueInput([this, keyEvent]
    {
        if (keyEvent.key() == bg2e::app::KeyEvent::KeyEscape)
        {
            finishTransformInteraction(false);
            return;
        }
        if ((!_volume || !_volume->handleDrag) && !_selection->sceneInputBlocked())
        {
            _input.keyDown(scene().get(), keyEvent);
        }
    });
}

void AppDelegate::keyUp(const bg2e::app::KeyEvent& keyEvent)
{
    if (_simulation)
    {
        _simulation->keyUp(keyEvent);
        return;
    }
    const auto key = keyEvent.key();
    if (const auto press = _transformKeys.find(key); press != _transformKeys.end())
    {
        press->second.released = true;
        if (!press->second.camera)
        {
            return;
        }
    }
    if (key == KeyEvent::KeySpace)
    {
        _spaceNavigation = false;
    }
    queueInput([this, keyEvent]
    {
        if (keyEvent.key() == KeyEvent::KeySpace)
        {
            _input.keyUp(scene().get(), KeyEvent(KeyEvent::KeyW));
            _input.keyUp(scene().get(), KeyEvent(KeyEvent::KeyE));
            if (!_libraryWorkspaceActive && !_volume)
            {
                _input.keyUp(scene().get(), KeyEvent(KeyEvent::KeyQ));
            }
        }
        _input.keyUp(scene().get(), keyEvent);
    });
}

void AppDelegate::relativeMouseMove(int dx, int dy)
{
    if (_simulation)
    {
        _simulation->relativeMouseMove(dx, dy);
    }
    else if (scene())
    {
        _input.relativeMouseMove(scene().get(), dx, dy);
    }
}

void AppDelegate::mouseMove(int x, int y)
{
    if (_simulation)
    {
        _simulation->mouseMove(x, y);
        return;
    }
    queueInput([this, x, y]
    {
        if (volumeSessionActive())
        {
            volumeMouseMove(x, y);
            return;
        }
        const auto p = inputPosition(x, y);
        if (_selection->mouseMove(_stage->sceneObject(), p.x, p.y))
        {
            _input.mouseMove(scene().get(), x, y);
        }
    });
}

void AppDelegate::mouseButtonDown(int button, int x, int y)
{
    if (_simulation)
    {
        // InputManager only forwards viewport presses while the cursor is free.
        // Let components handling this click make the final capture decision.
        if (button == 0)
        {
            _simulation->restoreCapture();
        }
        else if (button == 2)
        {
            _simulation->releaseIfNeeded();
        }
        _simulation->mouseButtonDown(button, x, y);
        return;
    }
    queueInput([this, button, x, y]
    {
        if (volumeSessionActive())
        {
            volumeMouseDown(button, x, y);
            return;
        }
        const auto p = inputPosition(x, y);
        if (_selection->mouseButtonDown(_stage->sceneObject(), button, p.x, p.y))
        {
            _input.mouseButtonDown(scene().get(), button, x, y);
        }
    });
}

void AppDelegate::mouseButtonUp(int button, int x, int y)
{
    if (_simulation)
    {
        _simulation->mouseButtonUp(button, x, y);
        return;
    }
    const bool additive = bg2e::app::Keyboard::shiftPressed();
    queueInput([this, button, x, y, additive]
    {
        if (volumeSessionActive())
        {
            volumeMouseUp(button, x, y, additive);
            return;
        }
        const auto p = inputPosition(x, y);
        if (_selection->mouseButtonUp(_stage->sceneObject(), button, p.x, p.y, bg2e::app::Keyboard::shiftPressed()))
        {
            _input.mouseButtonUp(scene().get(), button, x, y);
        }
    });
}

void AppDelegate::mouseWheel(int dx, int dy)
{
    if (_simulation)
    {
        _simulation->mouseWheel(dx, dy);
        return;
    }
    queueInput([this, dx, dy]
    {
        if (_volume && (_volume->gesture.active() || _volume->handleDrag))
        {
            return;
        }
        if (!_selection->sceneInputBlocked())
        {
            _input.mouseWheel(scene().get(), dx, dy);
        }
    });
}

void AppDelegate::resetCamera()
{
    if (!document() || commandFaulted())
    {
        return;
    }
    const auto generation = document()->generation;
    enqueueRendererUpdate(rendererGeneration(), [weak = weak_from_this(), generation](bg2e::draw::Renderer& renderer)
    {
        if (auto owner = weak.lock(); owner && owner->document() &&
            owner->document()->generation == generation && !owner->commandFaulted())
        {
            owner->finishTransformInteraction(true);
            if (owner->commandFaulted())
            {
                return;
            }
            owner->_stage->resetCamera();
            owner->_stage->markModified(bg2e::app::CommandCompatibility::Preserve);
            owner->sampleNavigation(false);
            renderer.invalidateHistories();
        }
    });
}


void AppDelegate::frameSelection()
{
    if (!_stage || !_selection || _pendingIo)
    {
        return;
    }
    std::shared_ptr<bg2e::scene::Node> target;
    if (auto* selected = _selection->selectedNode())
    {
        target = selected->shared_from_this();
    }
    if (!target || !_stage->contains(target.get()))
    {
        target = _stage->document().root;
    }
    if (!target)
    {
        return;
    }
    const auto weak = weak_from_this();
    const auto weakTarget = std::weak_ptr<bg2e::scene::Node>(target);
    const uint64_t generation = _stage->document().generation;
    enqueueRendererUpdate(rendererGeneration(), [weak, weakTarget, generation](bg2e::draw::Renderer& renderer)
    {
        auto owner = weak.lock();
        auto node = weakTarget.lock();
        if (!owner || !node || !owner->_stage || owner->_stage->document().generation != generation ||
            !owner->_stage->contains(node.get()))
        {
            return;
        }
        try
        {
            owner->finishTransformInteraction(true);
            if (owner->commandFaulted())
            {
                return;
            }
            if (!owner->_stage->frameNode(node.get()))
            {
                owner->_viewpointStatus = "Framing requires visible geometry and an authored orbit controller";
                return;
            }
        }
        catch (const std::exception& error)
        {
            owner->_viewpointStatus = error.what();
            return;
        }
        owner->_stage->markModified(bg2e::app::CommandCompatibility::Preserve);
        owner->sampleNavigation(false);
        owner->_viewpointStatus = "Camera framed " + node->name();
        renderer.invalidateHistories();
    });
}

void AppDelegate::analyzeBestView()
{
    if (!_stage || !_selection || _pendingIo || !_engine || !_engine->device())
    {
        return;
    }
    std::shared_ptr<bg2e::scene::Node> target;
    if (auto* selected = _selection->selectedNode())
    {
        target = selected->shared_from_this();
    }
    if (!target || !_stage->contains(target.get()))
    {
        target = _stage->document().root;
    }
    if (!target)
    {
        return;
    }
    const auto weak = weak_from_this();
    const auto weakTarget = std::weak_ptr<bg2e::scene::Node>(target);
    const uint64_t generation = _stage->document().generation;
    enqueueRendererUpdate(rendererGeneration(), [weak, weakTarget, generation](bg2e::draw::Renderer& renderer)
    {
        auto owner = weak.lock();
        auto node = weakTarget.lock();
        if (!owner || !node || !owner->_stage || owner->_stage->document().generation != generation ||
            !owner->_stage->contains(node.get()))
        {
            return;
        }
        try
        {
            owner->_viewpointStatus = "Analyzing camera views...";
            owner->_engine->device()->waitIdle();
            auto samples = owner->_stage->analyzeBestView(node.get());
            const auto* best = bg2e::utils::ViewpointAnalyzer::bestSample(samples);
            if (!best || best->analysis.visiblePixelCount == 0)
            {
                owner->_viewpointStatus = "Camera analysis found no visible model geometry";
                return;
            }
            const auto candidate = best->camera;
            const auto analysis = best->analysis;
            const float score = best->score;
            const size_t bestIndex = static_cast<size_t>(best - samples.data());
            std::vector<size_t> visible;
            for (size_t index = 0; index < analysis.pixelsPerSubmesh.size(); ++index)
            {
                if (analysis.pixelsPerSubmesh[index] > 0)
                {
                    visible.push_back(index);
                }
            }
            std::sort(visible.begin(), visible.end(), [&](size_t lhs, size_t rhs)
            {
                return analysis.pixelsPerSubmesh[lhs] > analysis.pixelsPerSubmesh[rhs];
            });
            owner->finishTransformInteraction(true);
            if (owner->commandFaulted())
            {
                return;
            }
            owner->_stage->applyViewpoint(candidate);
            owner->_stage->markModified(bg2e::app::CommandCompatibility::Preserve);
            owner->sampleNavigation(false);
            owner->_viewpointStatus = "Best of " + std::to_string(samples.size()) + " views (#" +
                std::to_string(bestIndex + 1) + "): " + std::to_string(analysis.visibleSubmeshCount) +
                "/" + std::to_string(owner->_stage->analyzedSubmeshes().size()) + " submeshes, " +
                std::to_string(analysis.visiblePixelCount) + " pixels, score " + std::to_string(score);
            const auto& submeshes = owner->_stage->analyzedSubmeshes();
            for (size_t rank = 0; rank < std::min<size_t>(visible.size(), 3); ++rank)
            {
                const size_t resultIndex = visible[rank];
                const uint32_t identifier = static_cast<uint32_t>(resultIndex + 1);
                if (identifier == 0 || identifier > submeshes.size() || submeshes[identifier - 1].identifier != identifier)
                {
                    continue;
                }
                const auto node = submeshes[identifier - 1].node.lock();
                if (node)
                {
                    owner->_viewpointStatus += "\n" + node->name() + " / submesh " +
                        std::to_string(submeshes[identifier - 1].submesh) + ": " +
                        std::to_string(analysis.pixelsPerSubmesh[resultIndex]) + " pixels";
                }
            }
            renderer.invalidateHistories();
        }
        catch (const std::exception& error)
        {
            owner->_viewpointStatus = std::string("Camera analysis failed: ") + error.what();
        }
    });
}

std::filesystem::path AppDelegate::chooseSavePath()
try
{
    return bg2e::db::getSceneSavePath();
}
catch (const std::exception& error)
{
    bg2e::app::MessageBox::showError("Scene save destination unavailable", error.what());
    return {};
}
catch (...)
{
    bg2e::app::MessageBox::showError("Scene save destination unavailable", "Could not select a destination for the scene.");
    return {};
}

void AppDelegate::requestOpen(const std::filesystem::path& path)
{
    if (path.empty() || !canOpenDocument())
    {
        return;
    }
    PendingIo operation;
    operation.path = path;
    operation.kind = PendingIo::Kind::Open;
    // Dirty prompts run after queued edits are flushed at the stopped boundary.
    _pendingIo = std::move(operation);
    _status = "Opening " + path.filename().string();
    requestSceneFrame();
}

void AppDelegate::openDocument()
{
    if (_pendingIo || sceneLoading())
    {
        return;
    }
    try
    {
        const auto path = bg2e::app::FileDialog::getPickFolderPath();
        requestOpen(path);
    }
    catch (const std::exception& error)
    {
        _status = std::string("Could not open the scene dialog: ") + error.what();
        bg2e::app::MessageBox::showWarning("Open Scene", _status, {{0, "OK", bg2e::app::MessageBox::Return}});
        requestSceneFrame();
    }
}

void AppDelegate::openDocument(const std::filesystem::path& path)
{
    requestOpen(path);
}

void AppDelegate::fileDropped(const std::filesystem::path& path)
{
    if (_simulation || _libraryWorkspaceActive)
    {
        return;
    }
    const auto extension = path.extension().string();
    if (extension == ".json" || extension == ".bg2scene" || extension == ".bg2e" || extension == ".vitscnj" ||
        std::filesystem::is_directory(path))
    {
        requestOpen(path);
    }
    else
    {
        importDocument(path);
    }
}

void AppDelegate::saveDocument(bool saveAs)
{
    if (!_stage || !_stage->document().root || _pendingIo || sceneLoading() ||
        (_volume && !volumePublicationAvailable()))
    {
        return;
    }
    auto path = saveAs || _stage->document().savePath.empty() ? chooseSavePath() : _stage->document().savePath;
    if (path.empty())
    {
        return;
    }
    PendingIo operation;
    operation.kind = PendingIo::Kind::Save;
    operation.generation = document()->generation;
    operation.destinationConfirmed = saveAs || document()->savePath.empty();
    operation.saveVolume = volumeSessionActive();
    operation.path = std::move(path);
    _pendingIo = std::move(operation);
    requestSceneFrame();
}

bool AppDelegate::confirmClose()
try
{
    if (_quitConfirmed)
    {
        return true;
    }
    if (_exportInProgress)
    {
        cancelPrefabOperation();
        _closeAfterExport = true;
        return false;
    }
    if (_pendingIo || sceneLoading())
    {
        return false; // Finish the pending transaction before offering another action.
    }
    if (_stage && !_preparing)
    {
        prepareFrame(); // Flush pending edits before deciding whether close needs a prompt.
    }
    using Box = bg2e::app::MessageBox;
    if (volumeSessionActive() &&
        (_volume->newNode || !_volume->history.atBaseline() || _volume->sample))
    {
        const int choice = Box::showWarning("Unsaved volume", "Discard the volume draft and continue quitting?",
            {{0, "Cancel", Box::Esc}, {1, "Discard"}});
        if (choice != 1)
        {
            return false;
        }
    }
    endVolumeSession();
    const bool settled = !_stage || flushDocumentCommands(true, true);
    if (!_stage || (!_stage->document().dirty && settled))
    {
        _quitConfirmed = true;
        return true;
    }
    const int choice = Box::showWarning("Unsaved document", "Save changes before closing?",
        {{0, "Cancel", Box::Esc}, {1, "Discard"}, {2, "Save", Box::Return}});
    if (choice == 1)
    {
        _quitConfirmed = true;
        return true;
    }
    if (choice != 2)
    {
        return false;
    }
    auto path = _stage->document().savePath.empty() ? chooseSavePath() : _stage->document().savePath;
    if (path.empty())
    {
        return false;
    }
    try
    {
        // MainLoop invokes this callback between frames, before command acquisition.
        _quitConfirmed = _stage->save(path, _stage->document().savePath.empty(), !settled);
        sampleNavigation(false);
        return _quitConfirmed;
    }
    catch (const std::exception& error)
    {
        _status = std::string("Save failed: ") + error.what();
        bg2e::app::MessageBox::showError("Scene save failed", _status);
        return false;
    }
}
catch (const std::exception& error)
{
    bg2e::app::MessageBox::showError("Could not prepare scene for closing",
        std::string(error.what()) + "\n\nThe document remains open. Use Save or Save As to preserve recoverable data.");
    return false;
}
catch (...)
{
    bg2e::app::MessageBox::showError("Could not prepare scene for closing",
        "An unknown error occurred. The document remains open. Use Save or Save As to preserve recoverable data.");
    return false;
}

void AppDelegate::confirmQuitRequest()
{
    if (!_quitPending)
    {
        return;
    }
    _quitPending = false;
    if (confirmClose())
    {
        _quitConfirmed = true;
    }
    if (_quitConfirmed && _quit)
    {
        _quit();
    }
}

void AppDelegate::prepareFrame()
{
    if (_exportInProgress)
    {
        return;
    }
    _preparing = true;
    struct ResetFlag {
        bool& flag;
        ~ResetFlag()
        {
            flag = false;
        }
    } reset{_preparing};
    if (_simulation && (!_simulationError.empty() || commandFaulted() ||
        (_pendingIo && _pendingIo->kind != PendingIo::Kind::Save && _pendingIo->kind != PendingIo::Kind::Export)))
    {
        stopSimulation();
    }
    if (_simulation && _previewAction)
    {
        auto action = std::exchange(_previewAction, {});
        try
        {
            action(*_simulation);
            _previewMessage.clear();
        }
        catch (const std::exception& error)
        {
            _previewMessage = error.what();
        }
    }
    if (_volume && !volumeSessionActive())
    {
        endVolumeSession();
    }
    if (!_simulation && !commandFaulted())
    {
        sampleNavigation(true);
    }
    retireBakeFrame();
    if (_workspaceTransition && !workspaceTransitionIdle())
    {
        _workspaceTransition.reset();
        _status = "Workspace switch requires an idle document";
    }
    processDocumentIo();
    if (sceneLoading())
    {
        return; // Keep renderer/import mutations stopped while the Loader owns the UI.
    }
    if (commandFaulted())
    {
        document()->commands->pump(); // Complete cancellation of dependent requests.
        if (_quitPending)
        {
            confirmQuitRequest();
        }
        return; // Preserve recovery resources until repair/replacement or teardown.
    }
    if (_selection && _stage && _selection->selectedNode() && !_stage->contains(_selection->selectedNode()))
    {
        _selection->deselect();
    }
    if (document() && document()->commands)
    {
        document()->commands->pump();
    }
    try
    {
        DefaultRenderLoopDelegate::prepareFrame();
    }
    catch (const std::exception& error)
    {
        if (!_simulation)
        {
            throw;
        }
        _simulationError = error.what();
        stopSimulation();
    }
    if (_exportInProgress || commandFaulted())
    {
        return;
    }
    processWorkspaceTransition();
    refreshVolumePreview();
    processImports();
    if (_exportInProgress)
    {
        return;
    }
    processReadActions();
    if (_stage)
    {
        _stage->synchronizeDirty();
        if (document()->commands)
        {
            if (document()->commands->retiredResourcesPending())
            {
                _engine->device()->waitIdleForResourceUpdate();
            }
            document()->commands->releaseRetired();
        }
    }
    if (auto deferred = dynamic_cast<bg2e::draw::RendererDeferred*>(renderer()))
    {
        const auto& error = deferred->environmentError();
        if (error != _lastEnvironmentError)
        {
            _lastEnvironmentError = error;
            if (error.empty())
            {
                _status = "Environment updated";
            }
            else
            {
                _status += (_status.empty() ? "" : "; ") + std::string("Environment update failed: ") + error;
            }
        }
    }
    if (!_simulation && _selection && _stage)
    {
        _selection->refreshSelection();
        if (_selection->selectedNode() && !_stage->contains(_selection->selectedNode()))
        {
            _selection->deselect();
        }
    }
    if (_stage)
    {
        _stage->releaseRetired(); // Renderer references were released before GPU resource cleanup.
    }
    refreshDrawableBrowser();
    if (_quitPending)
    {
        confirmQuitRequest();
    }
}

void AppDelegate::cleanup()
{
    if (_pendingIo && _pendingIo->candidate && _stage)
    {
        _stage->discardCandidate(_pendingIo->candidate);
    }
    _pendingIo.reset();
    _exportInProgress = false;
    _closeAfterExport = false;
    _asyncLoadInProgress = false;
    _sceneResourceLoad = false;
    _resumeAfterResourceLoad = false;
    cancelImports();
    _importServer.stop(); // Wake blocked HTTP handlers before joining the listener.
    _imports.shutdown(); // Join all CPU readers before any app/Engine teardown.
    setImportPaused(false);
    std::exception_ptr error;
    try
    {
        stopLightmapBake(true);
    }
    catch (...)
    {
        error = std::current_exception();
    }
    if (_stage && document()->commands)
    {
        try
        {
            // Producers are joined; drain before releasing history/module leases.
            _engine->device()->waitIdle();
            finishTransformInteraction(false);
            auto* previousRenderer = _commandRenderer;
            _commandRenderer = renderer();
            document()->commands->shutdown();
            _commandRenderer = previousRenderer;
            _stage->retireCommands();
        }
        catch (...)
        {
            _commandRenderer = nullptr;
            if (!error)
            {
                error = std::current_exception();
            }
            _stage->retireCommands();
        }
    }
    for (const auto& resume : _resumeTransformWriters)
    {
        resume();
    }
    _resumeTransformWriters.clear();
    _transformTransaction = 0;
    if (_settleUiInteractions)
    {
        _settleUiInteractions(false);
        _settleUiInteractions = {};
    }
    if (_toolsCleanup)
    {
        try
        {
            _toolsCleanup();
        }
        catch (...)
        {
            if (!error)
            {
                error = std::current_exception();
            }
        }
        _toolsCleanup = {};
    }
    if (_libraryCaptureCleanup)
    {
        _libraryCaptureCleanup();
        _libraryCaptureCleanup = {};
    }
    _selectionChanged = {};
    _volumeOverlay->setHandles({});
    _volume.reset();
    _deferredReads.clear();
    _clipboard.reset();
    bg2e::manipulation::GizmoComponent::setCurrentTransform(nullptr);
    if (_selection)
    {
        _selection->deselect();
        _selection.reset();
    }
    try
    {
        DefaultRenderLoopDelegate::cleanup();
    }
    catch (...)
    {
        if (!error)
        {
            error = std::current_exception();
        }
    }
    releaseSimulation();
    if (_stage)
    {
        try
        {
            _stage->cleanup();
        }
        catch (...)
        {
            if (!error)
            {
                error = std::current_exception();
            }
        }
        _stage.reset();
    }
    if (error)
    {
        std::rethrow_exception(error);
    }
}

}
