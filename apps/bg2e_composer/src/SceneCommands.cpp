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

#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
#include <bg2e/app/FileDialog.hpp>
#include "AppDelegate.hpp"
#include "command/scene/StructureCommands.hpp"
#include "command/scene/SelectionCommands.hpp"
#include "command/component/ComponentCommands.hpp"
#include "command/component/TextCommands.hpp"

#include <bg2e/app/PreferencesStore.hpp>
#include <bg2e/app/MessageBox.hpp>
#include <bg2e/reflection/Registration.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <stdexcept>
#include <cstdio>
#include <bg2e/manipulation/SelectableComponent.hpp>

namespace bg2e_composer {

namespace {

constexpr char editVolumeAction[] = "Edit Volume";

bg2e::reflection::TypeRegistration<bg2e::scene::GeometryBuilderComponent> geometryBuilderInspector(
    [](auto& type)
    {
        type.displayName("Geometry Builder");
        // Composer handles the reflected action through the inspector intent.
        type.action(editVolumeAction, [](bg2e::scene::GeometryBuilderComponent*) {});
    });

}

bool AppDelegate::textEditIntent(const std::shared_ptr<bg2e::scene::Component>& component,
    bg2e::ui::EditPhase phase, uint64_t interaction, const std::any& value)
try
{
    if (phase == bg2e::ui::EditPhase::Cancel)
    {
        return valueEditIntent(phase, interaction, {}, {});
    }
    if (!component || !document() || !_stage->contains(component->ownerNode()))
    {
        return false;
    }
    return valueEditIntent(phase, interaction,
        [stage = std::weak_ptr<StageScene>(_stage), target = std::weak_ptr<bg2e::scene::Component>(component),
            effects = valueEditEffects()]
        {
            return std::make_unique<command::component::EditText>(stage, target, effects);
        }, value);
}
catch (...)
{
    std::fprintf(stderr, "Text/font edit could not be queued; previous state retained.\n");
    return false;
}


void AppDelegate::reloadTextFonts()
{
    if (!document() || !settleEditDrafts())
    {
        return;
    }
    const auto generation = document()->generation;
    enqueueRendererUpdate(rendererGeneration(), [weak = weak_from_this(), generation](auto&)
    {
        if (auto owner = weak.lock(); owner && owner->document() && owner->document()->generation == generation)
        {
            if (auto* scene = owner->document()->root->scene())
            {
                scene->reloadTextFonts();
            }
            owner->requestSceneFrame();
        }
    });
    requestSceneFrame();
}


bg2e::app::CommandResult AppDelegate::submitSceneCommand(std::unique_ptr<bg2e::app::Command> action,
    command::Effects effects, command::Boundary boundary, command::Dispatcher::Completion completion)
{
    if (!document() || !document()->commands || (_pendingIo && !_settlingUiInteractions) || sceneLoading() || _imports.busy())
    {
        return {bg2e::app::CommandStatus::Rejected, "The document cannot accept this edit now"};
    }
    const auto generation = document()->generation;
    const auto stage = std::weak_ptr<StageScene>(_stage);
    auto result = document()->commands->submit(std::move(action), boundary, effects, [stage, generation]
    {
        auto owner = stage.lock();
        return owner && owner->document().generation == generation;
    }, std::move(completion));
    if (!result.accepted())
    {
        _status = std::string(result.message);
    }
    document()->commands->pump();
    requestSceneFrame();
    return result;
}


void AppDelegate::queueSceneCommand(std::function<std::unique_ptr<bg2e::app::Command>()> prepare, command::Effects effects)
{
    if (_simulation || !document() || commandFaulted() || _pendingIo || sceneLoading() || _imports.busy() || !settleEditDrafts())
    {
        return;
    }
    const auto generation = document()->generation;
    enqueueRendererUpdate(rendererGeneration(), [weak = weak_from_this(), generation, prepare = std::move(prepare), effects](auto&)
    {
        auto owner = weak.lock();
        if (!owner || !owner->document() || owner->document()->generation != generation || owner->commandFaulted())
        {
            return;
        }
        owner->finishTransformInteraction(true);
        if (owner->commandFaulted())
        {
            return;
        }
        try
        {
            auto action = prepare(); // Detached preparation only; publication belongs to execute.
            if (action)
            {
                struct SubmissionScope {
                    bool& settling;
                    bool previous;
                    ~SubmissionScope()
                    {
                        settling = previous;
                    }
                } scope{owner->_settlingUiInteractions, owner->_settlingUiInteractions};
                // This preparation request was admitted before pending IO.
                owner->_settlingUiInteractions = true;
                owner->submitSceneCommand(std::move(action), effects);
            }
        }
        catch (const std::exception& error)
        {
            owner->_status = error.what();
        }
        catch (...)
        {
            owner->_status = "Scene command preparation failed";
        }
    });
    requestSceneFrame();
}


std::vector<std::weak_ptr<bg2e::scene::Node>> AppDelegate::selectedSceneBranches() const
{
    return _selection ? _selection->selectedNodes() : std::vector<std::weak_ptr<bg2e::scene::Node>>{};
}


bool AppDelegate::selectionHistoryEnabled() const
{
    return document() && document()->commands && document()->commands->selectionHistoryEnabled();
}


void AppDelegate::toggleSelectionHistory()
{
    auto& preferences = bg2e::app::PreferencesStore::instance().preferences("draw.bg2e_composer.history");
    const bool enabled = !preferences.get<bool>("recordSelection", false);
    preferences.set<bool>("recordSelection", enabled);
    preferences.save();
    if (document() && document()->commands)
    {
        document()->commands->setSelectionHistoryEnabled(enabled);
    }
}


std::shared_ptr<bg2e::scene::Node> AppDelegate::takeTreeReveal()
{
    auto node = _pendingTreeReveal.lock();
    _pendingTreeReveal.reset();
    if (node && _selection && _selection->isSelected(node.get()))
    {
        return node;
    }
    return {};
}

void AppDelegate::selectPickedItem(bg2e::manipulation::SelectionItem item, bool additive,
    command::Dispatcher::Completion completion)
{
    std::optional<bg2e::manipulation::SelectionItem> submesh;
    if (item.kind == bg2e::manipulation::PickKind::Drawable && !item.node.expired())
    {
        submesh = item;
    }
    auto action = std::make_unique<command::scene::SetSelection>(_stage, _selection,
        item.node, additive, std::move(submesh), item.node.expired());
    if (_simulation || _libraryWorkspaceActive)
    {
        const auto result = action->execute(); // The pick already runs at the input boundary.
        if (!result.accepted())
        {
            _status = result.message;
        }
        if (completion)
        {
            completion(result);
        }
        requestSceneFrame();
        return;
    }
    submitSceneCommand(std::move(action), {}, command::Boundary::Conservative, std::move(completion));
}


void AppDelegate::selectTreeNode(std::weak_ptr<bg2e::scene::Node> node, bool additive)
{
    if (_libraryWorkspaceActive)
    {
        // Tree clicks originate in the UI. Apply them at the renderer boundary
        // without recording selection history, just like Library viewport picks.
        enqueueRendererUpdate(rendererGeneration(), [weak = weak_from_this(), node, additive](auto&)
        {
            const auto owner = weak.lock();
            const auto target = node.lock();
            if (!owner || !owner->_libraryWorkspaceActive || !owner->_selection || !target ||
                !owner->_stage || !owner->_stage->contains(target.get()))
            {
                return;
            }
            // Match SceneTree's submesh-zero highlight. Shift on an already
            // selected row removes the entire node, including any viewport picks.
            const auto* drawable = target->drawableRender();
            if (drawable && drawable->geometry() && drawable->submeshesCount() &&
                target->getComponent<bg2e::manipulation::SelectableComponent>() &&
                !(additive && owner->_selection->isSelected(target.get())))
            {
                owner->selectNode(target, 0, additive);
                return;
            }
            command::scene::SetSelection action(owner->_stage, owner->_selection, node, additive);
            const auto result = action.execute();
            if (!result.accepted())
            {
                owner->_status = result.message;
            }
            owner->requestSceneFrame();
        });
        requestSceneFrame();
        return;
    }
    submitSceneCommand(std::make_unique<command::scene::SetSelection>(_stage, _selection, std::move(node), additive));
}


void AppDelegate::selectNode(std::weak_ptr<bg2e::scene::Node> node, uint32_t submesh, bool additive)
{
    auto target = node.lock();
    auto* component = target ? target->drawableRender() : nullptr;
    if (!component || !component->geometry() || submesh >= component->submeshesCount())
    {
        return;
    }
    auto* selectable = target->getComponent<bg2e::manipulation::SelectableComponent>();
    if (!selectable)
    {
        return;
    }
    auto item = bg2e::manipulation::SelectionItem::forRenderable(*target, *component, submesh);
    selectPickedItem(item, additive);
}


void AppDelegate::selectAllSubmeshes(std::weak_ptr<bg2e::scene::Node> node)
{
    submitSceneCommand(std::make_unique<command::scene::SetSelection>(_stage, _selection, std::move(node)));
}


bg2e::app::CommandResult AppDelegate::editSubmeshMetadata(command::scene::MetadataRequest request)
try
{
    for (const auto& target : request.targets)
    {
        auto node = target.node.lock();
        if (node && node->getComponent<bg2e::scene::TextComponent>())
        {
            std::fprintf(stderr, "Text owns its procedural submesh metadata; use node name/Enabled and material properties.\n");
            return {bg2e::app::CommandStatus::Rejected, "Text submesh metadata is component-owned"};
        }
    }
    command::Effects effects;
    effects.renderHistories = true;
    effects.lightmapSources = request.field == command::scene::MetadataField::Visibility;
    return submitSceneCommand(std::make_unique<command::scene::EditMetadata>(_stage, std::move(request)),
        effects, command::Boundary::CpuValue);
}

catch (const std::exception& error)
{
    _status = error.what();
    bg2e::app::MessageBox::showError("Submesh property edit rejected", _status);
    return {bg2e::app::CommandStatus::Rejected, "Submesh property edit rejected; previous values retained"};
}
catch (...)
{
    _status = "Submesh property edit rejected; previous values retained";
    bg2e::app::MessageBox::showError("Submesh property edit rejected", _status);
    return {bg2e::app::CommandStatus::Rejected, "Submesh property edit rejected; previous values retained"};
}


bool AppDelegate::componentEditIntent(const std::shared_ptr<bg2e::scene::Component>& component,
    bg2e::ui::EditPhase phase, uint64_t interaction, const bg2e::ui::ReflectionEditIntent& intent)
{
    using namespace bg2e::ui;
    if (phase == EditPhase::Cancel && _valueEdit && _valueEdit->interaction == interaction)
    {
        return valueEditIntent(phase, interaction, {}, {});
    }
    if (auto environment = std::dynamic_pointer_cast<bg2e::scene::EnvironmentComponent>(component);
        environment && intent.path.size() == 1 && intent.path.front().property == "environmentImage")
    {
        if (phase == EditPhase::Cancel)
        {
            return true;
        }
        if (!document() || commandFaulted() || !_stage->contains(environment->ownerNode()) ||
            !command::supportedComponent(*environment))
        {
            return false;
        }
        if (phase == EditPhase::Commit)
        {
            try
            {
                queueEnvironmentEdit(environment, intent);
            }
            catch (...)
            {
                return false;
            }
        }
        return true;
    }
    if (phase == EditPhase::Cancel)
    {
        return true;
    }
    if (!document() || !component || (!_stage->contains(component->ownerNode()) && component->ownerNode() != _stage->fillLightNode().get()) ||
        !command::component::supportedProperty(*component, intent))
    {
        _status = "This property requires a dedicated reversible editor adapter";
        return false;
    }
    return valueEditIntent(phase, interaction,
        [stage = std::weak_ptr<StageScene>(_stage), target = std::weak_ptr<bg2e::scene::Component>(component),
            intent, effects = valueEditEffects()]
        {
            return std::make_unique<command::component::EditProperty>(stage, target, intent,
                command::component::Action::Property, effects);
        }, intent);
}

void AppDelegate::componentAction(const std::shared_ptr<bg2e::scene::Component>& component,
    const bg2e::ui::ReflectionActionIntent& intent)
{
    using command::component::Action;
    if (!settleEditDrafts())
    {
        return;
    }
    if (auto capture = std::dynamic_pointer_cast<bg2e::scene::EnvironmentCaptureComponent>(component);
        capture && intent.objectPath.empty() && intent.action == "exportAssets")
    {
        if (!workspaceTransitionIdle() || _workspaceTransition || lightmapBakeActive())
        {
            _status = "Environment capture requires an idle document";
            return;
        }
        auto folder = capture->directory();
        std::error_code error;
        if (!std::filesystem::is_directory(folder, error))
        {
            folder = bg2e::app::FileDialog().pickFolder();
            if (folder.empty())
            {
                return;
            }
            bg2e::ui::ReflectionEditIntent change{{{capture->typeName(), "directory", {}, false}},
                bg2e::reflection::PropertyType::Path, folder};
            const auto generation = document()->generation;
            auto result = document()->commands->submit(std::make_unique<command::component::EditProperty>(
                _stage, capture, change), command::Boundary::CpuValue, {},
                [this, generation, capture]
                {
                    return document() && document()->generation == generation && _stage->contains(capture->ownerNode());
                },
                [this, capture, folder](bg2e::app::CommandResult applied)
                {
                    if (applied.accepted())
                    {
                        exportEnvironmentCapture(capture, folder);
                    }
                });
            if (!result.accepted())
            {
                _status = std::string(result.message);
            }
            document()->commands->pump();
            requestSceneFrame();
            return;
        }
        exportEnvironmentCapture(capture, folder);
        return;
    }
    if (const auto builder = std::dynamic_pointer_cast<bg2e::scene::GeometryBuilderComponent>(component);
        builder && intent.objectPath.empty() && intent.action == editVolumeAction)
    {
        auto* node = builder->ownerNode();
        if (canEditVolume(node) && node->getComponent<bg2e::scene::GeometryBuilderComponent>() == builder.get())
        {
            editVolume(node->weak_from_this());
        }
        return;
    }
    if (auto owner = std::dynamic_pointer_cast<bg2e::scene::DrawableComponent>(component);
        owner && intent.objectPath.empty() && intent.action == "Swap Drawable")
    {
        replaceOwnerDrawable(owner);
        return;
    }
    Action action;
    if (!component || !intent.objectPath.empty() || !command::supportedComponent(*component))
    {
        _status = "This action requires a dedicated reversible editor adapter";
        return;
    }
    if (dynamic_cast<bg2e::scene::TransformComponent*>(component.get()) && intent.action == "setIdentity")
    {
        action = Action::TransformIdentity;
    }
    else if (dynamic_cast<bg2e::scene::CameraComponent*>(component.get()) && intent.action == "resetProjection")
    {
        action = Action::ResetProjection;
    }
    else if (dynamic_cast<bg2e::scene::OrbitCameraComponent*>(component.get()) && intent.action == "reset")
    {
        action = Action::ResetOrbit;
    }
    else
    {
        _status = "This action requires a dedicated reversible editor adapter";
        return;
    }
    queueSceneCommand([weak = weak_from_this(), target = std::weak_ptr<bg2e::scene::Component>(component), action]
    {
        auto owner = weak.lock();
        auto component = target.lock();
        if (!owner || !component)
        {
            throw std::logic_error("Component action receiver expired");
        }
        return std::make_unique<command::component::EditProperty>(owner->_stage, component,
            bg2e::ui::ReflectionEditIntent{}, action);
    });
}

}
