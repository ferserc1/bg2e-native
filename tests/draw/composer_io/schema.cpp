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

#include <bg2e/app/CommandHistory.hpp>
#include <bg2e/db/scene.hpp>
#include <bg2e/db/detail/EditableScene.hpp>
#include <bg2e/scene/ComponentEditing.hpp>
#include <bg2e/physics/SimulationDelegate.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <bg2e/scene/TriggerComponent.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>

#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

class CustomTransform final : public bg2e::scene::TransformComponent {
  public:
    BG2E_COMPONENT_TYPE_NAME("ComposerSchemaCustomTransform");

    std::shared_ptr<bg2e::scene::Component> clone() const override
    {
        auto result = std::make_shared<CustomTransform>(*this);
        result->_owner = nullptr;
        return result;
    }

};

class SlicedTransform final : public bg2e::scene::TransformComponent {
  public:
    BG2E_COMPONENT_TYPE_NAME("ComposerInvalidSlicedTransform");
};

class FailedSaveComponent final : public bg2e::scene::TransformComponent {
  public:
    BG2E_COMPONENT_TYPE_NAME("FailedSaveComponent");

    std::shared_ptr<bg2e::json::JsonNode> serializeReferences(const std::filesystem::path&) override
    {
        throw std::runtime_error("Simulated failed texture edit");
    }
};

class EmptySaveComponent final : public bg2e::scene::TransformComponent {
  public:
    BG2E_COMPONENT_TYPE_NAME("EmptySaveComponent");

    std::shared_ptr<bg2e::json::JsonNode> serializeReferences(const std::filesystem::path&) override
    {
        return nullptr;
    }
};

void editableScenePreflight()
{
    using namespace bg2e;
    auto record = json::JSON(json::JsonObject{{"type", json::JSON("missing.ProjectComponent")}});
    auto components = json::JSON(json::JsonList{record});
    auto nested = json::JSON(json::JsonObject{{"name", json::JSON("Nested")}, {"components", components}});
    auto root = json::JSON(json::JsonObject{{"children", json::JSON(json::JsonList{nested})}});
    auto nodes = json::JSON(json::JsonList{root});
    auto reject = [&](const std::string& reason)
    {
        try
        {
            db::detail::checkEditableNodes(json::ArrayReader(nodes));
        }
        catch (const std::invalid_argument& error)
        {
            const std::string message = error.what();
            return message.find("Nested") != std::string::npos && message.find(reason) != std::string::npos;
        }
        return false;
    };
    require(reject("missing.ProjectComponent"), "Missing nested provider was not diagnosed");
    record->objectValue()["type"] = json::JSON("Camera");
    require(db::detail::checkEditableNodes(json::ArrayReader(nodes)) == 2, "Valid nested scene rejected");
    root->objectValue()["id"] = json::JSON("root");
    nested->objectValue()["id"] = json::JSON("child");
    record->objectValue()["id"] = json::JSON("component");
    record->objectValue()["target"] = json::JSON("root");
    auto imported = db::detail::importNodeRecords(json::ArrayReader(nodes));
    auto importedRoot = imported->listValue().at(0);
    auto importedChild = importedRoot->objectValue().at("children")->listValue().at(0);
    require(!importedRoot->objectValue().contains("id") && !importedChild->objectValue().contains("id") &&
        root->objectValue().contains("id") && nested->objectValue().contains("id") &&
        importedChild->objectValue().at("components")->listValue().at(0) == record &&
        record->objectValue().at("id")->stringValue() == "component" &&
        record->objectValue().at("target")->stringValue() == "root",
        "Import must strip only node IDs and leave the source document intact");
    components->listValue().push_back(record);
    require(reject("duplicate component Camera"), "Duplicate component would overwrite an earlier record");
    record->objectValue().erase("type");
    require(reject("missing component type"), "Untyped component would be silently dropped");
}

void propertyEditing()
{
    using namespace bg2e;
    using namespace bg2e::scene::editing;
    using app::CommandStatus;
    auto node = std::make_shared<scene::Node>("Property owner");
    auto capture = std::make_shared<scene::EnvironmentCaptureComponent>();
    auto environment = std::make_shared<scene::EnvironmentComponent>();
    node->addComponent(capture);
    node->addComponent(environment);
    auto history = app::CommandHistory::entriesOnly(5, {}, {});
    const auto original = capture->baseName();
    PropertyEdit name{{{capture->typeName(), "baseName", {}, false}},
        reflection::PropertyType::String, std::string("Preview")};
    require(history->beginTransaction(editProperty(capture, name)).accepted() &&
        history->updateTransaction(name).accepted() && capture->baseName() == "Preview",
        "String preview failed");
    auto invalid = name;
    invalid.path.front().property = "directory";
    require(history->updateTransaction(invalid).status == CommandStatus::Rejected &&
        capture->baseName() == "Preview", "Changed path modified the preview");
    require(history->cancelTransaction().accepted() && capture->baseName() == original &&
        history->undoCount() == 0, "Cancellation retained history or changed the baseline");

    require(history->execute(editProperty(capture, name)).status == CommandStatus::Applied,
        "String command failed");
    name.proposed = std::string("Later");
    auto stale = editProperty(capture, name);
    require(history->execute(editMembership(node, capture, nullptr)).accepted() &&
        stale->execute().status == CommandStatus::Rejected && capture->baseName() == "Preview",
        "Detached target accepted a stale edit");
    require(history->undo().accepted() && capture->ownerNode() == node.get() &&
        history->undo().accepted() && capture->baseName() == original &&
        history->redo().accepted() && capture->baseName() == "Preview",
        "Restored component lost its property history");
    auto trigger = std::make_shared<scene::TriggerComponent>();
    node->addComponent(trigger);
    const auto baseline = trigger->settings();
    PropertyEdit radius{{{trigger->typeName(), "radius", {}, false}},
        reflection::PropertyType::Float, 1.25f};
    require(history->beginTransaction(editProperty(trigger, radius)).accepted() &&
        history->updateTransaction(radius).accepted(), "Trigger preview failed");
    radius.proposed = -1.0f;
    require(history->updateTransaction(radius).status == CommandStatus::Failed &&
        trigger->settings().radius == 1.25f && history->cancelTransaction().accepted() &&
        trigger->settings() == baseline, "Invalid trigger setting lost the preceding preview or baseline");

    const bool visible = environment->skyboxVisible();
    PropertyEdit visibility{{{environment->typeName(), "skyboxVisible", {}, false}},
        reflection::PropertyType::Bool, !visible};
    require(history->execute(editProperty(environment, visibility)).accepted() &&
        environment->skyboxVisible() != visible && history->undo().accepted() &&
        environment->skyboxVisible() == visible, "Boolean property did not round-trip");
}

void structuralEditing()
{
    using namespace bg2e;
    using namespace bg2e::scene::editing;
    using app::CommandStatus;
    auto root = std::make_shared<scene::Node>("Root");
    auto first = std::make_shared<scene::Node>("First");
    auto branch = std::make_shared<scene::Node>("Branch");
    auto last = std::make_shared<scene::Node>("Last");
    root->addChild(first);
    root->addChild(branch);
    root->addChild(last);
    auto transform = createComponent("Transform");
    auto camera = createComponent("Camera");
    camera->setPriority(transform->priority());
    auto history = app::CommandHistory::entriesOnly(5, {}, {});
    const auto apply = [&](std::unique_ptr<app::Command> command)
    {
        require(history->execute(std::move(command)).status == CommandStatus::Applied,
            "Structural edit failed");
    };
    apply(editMembership(branch, nullptr, transform));
    apply(editMembership(branch, nullptr, camera));
    const auto order = branch->orderedComponents();
    apply(editMembership(branch, transform, nullptr));
    require(!transform->ownerNode(), "Removed component is still attached");
    require(history->undo().status == CommandStatus::Applied && branch->orderedComponents() == order &&
        transform->ownerNode() == branch.get(), "Undo lost component identity or equal-priority order");
    require(history->redo().status == CommandStatus::Applied && !transform->ownerNode(),
        "Redo did not detach the same instance");
    require(history->undo().status == CommandStatus::Applied, "Could not restore component");
    auto duplicate = editMembership(branch, nullptr, createComponent("Transform"));
    require(duplicate->execute().status == CommandStatus::Rejected && branch->orderedComponents() == order,
        "Duplicate membership was published");

    auto child = std::make_shared<scene::Node>("Nested");
    child->addComponent(new scene::TransformComponent());
    branch->addChild(child);
    const auto siblings = root->children();
    auto copy = cloneBranch(*branch);
    require(!copy->parent() && copy->identifier() != branch->identifier() &&
        copy->transform() != branch->transform() && copy->children().front()->parent() == copy.get(),
        "Branch clone shares authored identity");
    copy->children().front()->transform()->setTranslation(3, 4, 5);
    require(child->transform()->translation() != glm::vec3(3, 4, 5), "Nested clone shares transform state");
    apply(editNodes(NodeEdit::Remove, {branch, child, branch}, {}, {}));
    require(!branch->parent() && child->parent() == branch.get(), "Nested removal split the branch");
    require(history->undo().status == CommandStatus::Applied && root->children() == siblings,
        "Removal undo lost sibling order");
    apply(editNodes(NodeEdit::Replace, {copy}, root, branch));
    require(root->children()[1] == copy && !branch->parent(), "Replacement lost sibling position");
    require(history->undo().status == CommandStatus::Applied && root->children() == siblings,
        "Replacement undo lost original identity");
    apply(editNodes(NodeEdit::Reparent, {branch}, first, {}));
    require(branch->parent() == first.get(), "Reparent failed");
    require(history->undo().status == CommandStatus::Applied && root->children() == siblings,
        "Reparent undo lost original position");
    auto cycle = editNodes(NodeEdit::Reparent, {branch}, child, {});
    require(cycle->execute().status == CommandStatus::Rejected && root->children() == siblings,
        "Cycle changed the hierarchy");

    auto insertion = editNodes(NodeEdit::Insert, {copy}, root, {});
    require(insertion->execute().status == CommandStatus::Applied && root->children().back() == copy,
        "Insertion lost the detached instance");
    require(insertion->undo().status == CommandStatus::Applied && root->children() == siblings,
        "Insertion undo lost sibling order");
    root->addChild(new scene::Node("Unexpected sibling"));
    const auto changed = root->children();
    require(insertion->redo().status == CommandStatus::Rejected && root->children() == changed &&
        !copy->parent(), "Stale insertion overwrote a newer sibling");

    auto pending = editNodes(NodeEdit::Insert, {copy}, root, {});
    copy->children().front()->addComponent(new CustomTransform());
    require(pending->execute().status == CommandStatus::Rejected && root->children() == changed &&
        !copy->parent(), "Invalid descendant caused partial insertion");
}

void partialSave(const std::filesystem::path& directory)
{
    using namespace bg2e;
    auto root = std::make_shared<scene::Node>("recoverable root");
    auto broken = std::make_shared<scene::Node>("broken node");
    broken->addComponent(new FailedSaveComponent());
    broken->addChild(new scene::Node("preserved grandchild"));
    root->addChild(broken);
    auto empty = std::make_shared<scene::Node>("empty serializer");
    empty->addComponent(new EmptySaveComponent());
    root->addChild(empty);
    root->addChild(new scene::Node("preserved sibling"));
    db::SceneSaveReport report;
    const auto path = directory / "partial-save.json";
    require(db::saveSceneReferences(root.get(), path, nullptr, report), "One failed component aborted the scene save");
    require(report.error.empty() && report.warnings.size() >= 2, "Partial save was not reported");
    auto document = db::readSceneDocument(path);
    require(document->objectValue().contains("saveWarnings"), "Recovery warnings were not persisted");
    auto loaded = db::loadScene(path);
    auto recovered = loaded->rootNode()->children().at(0);
    require(recovered->name() == root->name() && recovered->children().size() == 3,
        "Partial save lost root or siblings");
    require(recovered->children().at(0)->children().at(0)->name() == "preserved grandchild",
        "Failed parent component discarded its descendants");
    const auto previous = document->serialize();
    require(db::saveSceneReferences(root.get(), path, nullptr, report), "Repeated partial save failed");
    bool backupFound = false;
    for (const auto& entry : std::filesystem::directory_iterator(directory))
    {
        if (entry.path().filename().string().ends_with(".previous.json") &&
            db::readSceneDocument(entry.path())->serialize() == previous)
        {
            backupFound = true;
        }
    }
    require(backupFound, "Partial overwrite did not retain the previous document");
    // A failed final publication must preserve a previous valid destination.
    require(!db::saveSceneReferences(root.get(), directory, nullptr, report),
        "Publishing over a directory unexpectedly succeeded");
    require(!report.error.empty(), "Unrecoverable filesystem error was not reported");
    require(db::readSceneDocument(path)->objectValue().contains("scene"), "Failed save damaged the prior scene");
}

void ambiguousPlayer()
{
    using namespace bg2e::scene;
    auto node = std::make_shared<Node>("Two controllers");
    auto base = std::make_shared<PlayerControllerComponent>();
    auto fps = std::make_shared<FirstPersonControllerComponent>();
    node->addComponent(base);
    node->addComponent(fps);
    fps->setPriority(base->priority() + 1);
    Scene scene;
    scene.setSceneRoot(node);
    scene.setMainPlayer(base.get());
    require(scene.mainPlayer() == fps.get() && scene.players().size() == 1 && scene.players().front() == fps.get(),
        "Player selection must use the first controller in component order");
    unsigned warnings = 0;
    for (const auto& entry : validateNodeComponents(*node))
    {
        if (entry.issue.code == "player.multiple" && entry.issue.severity == ComponentIssueSeverity::Warning)
        {
            ++warnings;
        }
    }
    require(warnings == 2, "Both player controllers must report the ambiguity as a warning");
    node->removeComponent(fps);
    require(!base->checkCompatibility(*base) && scene.mainPlayer() == base.get(),
        "Removing the extra controller did not restore unique selection");
}

void editorVisibility()
{
    using namespace bg2e::scene;
    auto root = std::make_shared<Node>("Root");
    auto branch = std::make_shared<Node>("Branch");
    auto child = std::make_shared<Node>("Child");
    root->addChild(branch);
    branch->addChild(child);
    branch->setVisible(false);
    require(child->effectivelyVisible() && !branch->clone()->visible(), "Detached visibility or clone lost local state");
    Scene owner;
    owner.setSceneRoot(root);
    require(!owner.isEditing() && child->effectivelyVisible(), "Runtime applied editor visibility");
    owner.setEditing(true);
    require(!child->effectivelyVisible() && child->visible() && branch->enabled() && root->effectivelyVisible(),
        "Hiding a parent changed local visibility, enablement or an ancestor");
    child->setVisible(false);
    branch->setVisible(true);
    require(!child->effectivelyVisible() && branch->effectivelyVisible(), "Showing a parent exposed a hidden child");
    owner.setEditing(false);
    require(child->effectivelyVisible() && !child->visible(), "Leaving editing lost the local visibility flag");
}

void targetLookup()
{
    using namespace bg2e::scene;
    Scene source;
    auto root = std::make_shared<Node>("Root");
    auto branch = std::make_shared<Node>("Branch");
    auto target = std::make_shared<Node>("Target");
    const auto id = target->identifier();
    require(!source.findTarget(id), "An empty scene returned a target");
    root->addChild(branch);
    branch->addChild(target);
    branch->setDisabled(true);
    source.setSceneRoot(root);
    require(source.findTarget(root->identifier()) == root.get() && source.findTarget(id) == target.get(),
        "UUID lookup skipped the root or a disabled branch");
    require(!source.findTarget("") && !source.findTarget("Target"), "Lookup matched an empty ID or a node name");

    Scene preview;
    auto copy = target->createSnapshotNode();
    preview.setSceneRoot(copy);
    require(preview.findTarget(id) == copy.get() && source.findTarget(id) == target.get(),
        "Lookup escaped the active scene tree");
    branch->removeChild(target);
    require(!source.findTarget(id), "Lookup returned a detached node");
    preview.releaseSceneRoot();
    require(!preview.findTarget(id), "Lookup returned a released root");
}

void cameraSelection(const std::filesystem::path& directory)
{
    using namespace bg2e;
    auto first = std::make_shared<scene::Node>("First");
    first->addComponent(new scene::CameraComponent());
    first->camera()->setProjection(new math::PerspectiveProjection());
    auto second = first->clone();
    second->setName("Selected");
    first->addChild(second);
    auto snapshot = first->createSnapshotNode();
    require(snapshot.get() != first.get() && snapshot->name() == first->name() &&
        snapshot->identifier() == first->identifier() && !snapshot->parent() && !snapshot->scene() &&
        snapshot->children().empty() && snapshot->orderedComponents().empty(),
        "A simulation snapshot must start detached with only the source name and ID");
    snapshot->addChild(second->createSnapshotNode());
    require(snapshot->children().at(0)->identifier() == second->identifier() && second->parent() == first.get(),
        "Simulation changed the child identity or moved the original node");
    auto copy = first->clone();
    const auto& id = copy->identifier();
    require(id.size() == 36 && id[14] == '4' && id != first->identifier() &&
        copy->children().front()->identifier() != second->identifier(),
        "Cloning must assign fresh UUIDs throughout the subtree");

    scene::Scene original;
    original.setSceneRoot(first);
    first->addComponent(new scene::PlayerControllerComponent());
    second->addComponent(new scene::PlayerControllerComponent());
    original.setMainPlayer(second->getComponent<scene::PlayerControllerComponent>());
    original.setMainCamera(second->camera());
    original.updateCamera();
    require(original.mainCamera() == second->camera(), "Camera refresh lost explicit selection");
    const auto path = directory / "camera-selection.json";
    db::saveSceneReferences(first.get(), path);
    auto restored = db::loadScene(path);
    auto restoredParent = restored->rootNode()->children().at(0);
    require(restoredParent->identifier() == first->identifier() &&
        restoredParent->children().at(0)->identifier() == second->identifier(),
        "Loading changed the saved parent or child UUID");
    require(restored->mainCamera()->ownerNode()->name() == "Selected", "Camera reference did not round-trip");

    require(restored->mainPlayer() && restored->mainPlayer()->ownerNode() == restored->mainCamera()->ownerNode(),
        "Player reference did not round-trip");
    physics::SimulationDelegate simulation;
    simulation.start(restored);
    restored->setActivePlayer(restored->players().at(0));
    require(restored->mainCamera() != restored->configuredMainCamera(),
        "The runtime override must use a different camera for this test");
    const auto runningPath = directory / "running-selection.json";
    db::saveSceneReferences(restored->rootNode(), runningPath);
    simulation.stop();
    auto savedWhileRunning = db::loadScene(runningPath);
    require(!savedWhileRunning->isSimulating() && savedWhileRunning->mainPlayer() &&
        savedWhileRunning->mainCamera()->ownerNode()->name() == "Selected" &&
        savedWhileRunning->mainPlayer()->ownerNode() == savedWhileRunning->mainCamera()->ownerNode(),
        "Saving a running scene persisted the runtime override");

    auto damaged = db::readSceneDocument(path);
    auto& fields = damaged->objectValue();
    auto parent = fields.at("scene")->listValue().front();
    auto child = parent->objectValue().at("children")->listValue().front();
    parent->objectValue()["id"] = child->objectValue().at("id");
    auto recovered = scene::Scene::deserialize(damaged, directory);
    auto owner = recovered->rootNode()->children().front();
    auto duplicate = owner->children().front();
    require(owner->identifier() == second->identifier() &&
        owner->identifier() != duplicate->identifier() && duplicate->identifier().size() == 36 &&
        recovered->mainCamera() == owner->camera() && recovered->mainPlayer() &&
        recovered->mainPlayer()->ownerNode() == owner.get(), "Duplicate ID displaced the first node");
    const auto repairedPath = directory / "repaired-selection.json";
    db::saveSceneReferences(owner.get(), repairedPath);
    auto repaired = db::readSceneDocument(repairedPath)->objectValue().at("scene")->listValue().front();
    require(repaired->objectValue().at("children")->listValue().front()->objectValue().at("id")->stringValue()
        == duplicate->identifier(), "Saving did not replace the duplicate ID");

    parent->objectValue()["components"] = json::JSON(json::JsonList{});
    recovered = scene::Scene::deserialize(damaged, directory);
    require(recovered->mainCamera()->ownerNode()->name() == "Selected" &&
        recovered->hasPlayerSelection() && !recovered->mainPlayer(),
        "References to a node without the requested components did not recover");
    fields["mainCamera"] = json::JSON("missing");
    fields["mainPlayer"] = json::JSON("missing");
    recovered = scene::Scene::deserialize(damaged, directory);
    require(recovered->mainCamera()->ownerNode()->name() == "Selected" && !recovered->mainPlayer(),
        "Missing reference targets did not recover");
    child->objectValue()["components"] = json::JSON(json::JsonList{});
    bool rejected = false;
    try
    {
        (void)scene::Scene::deserialize(damaged, directory);
    }
    catch (const std::runtime_error&)
    {
        rejected = true;
    }
    require(rejected, "An invalid camera selection without a fallback was accepted");

    auto legacy = db::readSceneDocument(path);
    legacy->objectValue().erase("mainCamera");
    legacy->objectValue().erase("mainPlayer");
    auto legacyParent = legacy->objectValue().at("scene")->listValue().at(0);
    legacyParent->objectValue().erase("id");
    legacyParent->objectValue().at("children")->listValue().at(0)->objectValue()["id"] = json::JSON("");
    auto fallback = scene::Scene::deserialize(legacy, directory);
    require(fallback->mainCamera()->ownerNode()->name() == "First", "Missing selection must use traversal order");
    auto generated = fallback->rootNode()->children().at(0);
    auto generatedChild = generated->children().at(0);
    require(generated->identifier().size() == 36 && generatedChild->identifier().size() == 36 &&
        generated->identifier() != generatedChild->identifier(),
        "Missing and empty IDs must receive distinct UUIDs");
    const auto upgradedPath = directory / "upgraded-selection.json";
    db::saveSceneReferences(generated.get(), upgradedPath);
    auto upgraded = db::loadScene(upgradedPath);
    auto upgradedParent = upgraded->rootNode()->children().at(0);
    require(upgradedParent->identifier() == generated->identifier() &&
        upgradedParent->children().at(0)->identifier() == generatedChild->identifier(),
        "Generated UUIDs did not survive the next save and load");

    auto previous = second->getComponent<scene::PlayerControllerComponent>()->shared_from_this();
    second->removeComponent(previous);
    require(!original.mainPlayer(), "Detached controller remained selected");
    auto replacement = std::make_shared<scene::PlayerControllerComponent>();
    second->addComponent(replacement);
    require(original.mainPlayer() == replacement.get(), "Replacing a controller lost the selected node");

    original.setMainPlayer(nullptr);
    first->removeChild(second);
    original.updateCamera();
    require(original.mainCamera() == first->camera(), "Detached camera remained active");
    db::saveSceneReferences(first.get(), path);
    auto withoutPlayer = db::loadScene(path);
    require(withoutPlayer->hasPlayerSelection() && !withoutPlayer->mainPlayer(),
        "Explicit null must suppress automatic selection of the sole player");
    auto automatic = db::readSceneDocument(path);
    automatic->objectValue().erase("mainPlayer");
    auto legacyPlayer = scene::Scene::deserialize(automatic, directory);
    require(!legacyPlayer->hasPlayerSelection() && legacyPlayer->mainPlayer(),
        "A missing reference must allow automatic selection of the sole player");
}

void environmentSelection(const std::filesystem::path& directory)
{
    using namespace bg2e;
    auto root = std::make_shared<scene::Node>("environment scene");
    auto first = std::make_shared<scene::Node>("first environment");
    auto active = std::make_shared<scene::EnvironmentComponent>();
    first->addComponent(active);
    root->addChild(first);
    scene::Scene owner;
    owner.setSceneRoot(root);
    owner.setMainEnvironment(active.get());
    auto ignored = std::make_shared<scene::EnvironmentComponent>();
    root->addComponent(ignored); // Earlier in traversal, but not explicitly selected.
    owner.updateEnvironment();
    require(owner.mainEnvironment() == active.get(), "A newly added environment stole active selection");
    active->setSkyHorizonColor(base::Color(0.9f,0.1f,0.2f));
    active->setEnvironmentImage("sample.hdr");
    active->setEnvironmentImage("");
    require(owner.mainEnvironment() == active.get() && active->skyHorizonColor().r == 0.9f,
        "In-place colors/image clearing lost active environment state");
    first->removeComponent(active);
    owner.updateEnvironment();
    require(owner.hasExplicitMainEnvironment() && !owner.mainEnvironment(),
        "Removing active Environment promoted an ignored component instead of default sky");
    first->addComponent(active);
    owner.setMainEnvironment(active.get());
    first->setEnabled(false);
    require(!owner.mainEnvironment(), "Disabled environment branch remained active");
    owner.setMainEnvironment(nullptr);
    first->setEnabled(true);
    require(!owner.mainEnvironment(), "Explicit default sky was replaced by traversal fallback");
    owner.setMainEnvironment(active.get());
    root->removeChild(first);
    require(!owner.mainEnvironment(), "Detached environment branch remained active");
    bool rejected = false;
    try
    {
        owner.setMainEnvironment(active.get());
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    require(rejected, "Environment from outside the scene was accepted");
    auto next = std::make_shared<scene::EnvironmentComponent>();
    first->addComponent(next);
    root->addChild(first);
    owner.setMainEnvironment(next.get());
    require(owner.mainEnvironment() == next.get(), "A new environment could not replace explicit default sky");
    next->setEnvironmentImage("selected.hdr");
    next->setSkyZenithColor(base::Color(0.7f,0.2f,0.1f));
    require(owner.mainEnvironment() == next.get() && next->environmentImage() == "selected.hdr" &&
        std::abs(next->skyZenithColor().r - 0.7f) < 0.0001f,
        "Selected HDR/colors do not remain on the active scene component");
    owner.releaseSceneRoot();
    require(!owner.hasExplicitMainEnvironment() && !owner.mainEnvironment(),
        "Released scene retained active environment references");
    scene::Scene legacy;
    legacy.setSceneRoot(root);
    require(!legacy.hasExplicitMainEnvironment() && legacy.mainEnvironment() == ignored.get(),
        "Explicit selection changed default scene traversal for existing clients");
    legacy.releaseSceneRoot();
    auto disabledRoot = std::make_shared<scene::Node>("disabled environment branch");
    auto disabledNode = std::make_shared<scene::Node>("disabled HDR");
    auto disabledEnvironment = std::make_shared<scene::EnvironmentComponent>();
    disabledNode->addComponent(disabledEnvironment);
    disabledNode->setEnabled(false);
    auto enabledNode = std::make_shared<scene::Node>("enabled HDR");
    auto enabledEnvironment = std::make_shared<scene::EnvironmentComponent>();
    enabledNode->addComponent(enabledEnvironment);
    disabledRoot->addChild(disabledNode);
    disabledRoot->addChild(enabledNode);
    scene::Scene disabledScene;
    disabledScene.setSceneRoot(disabledRoot);
    require(disabledScene.mainEnvironment() == enabledEnvironment.get(),
        "Automatic environment selection chose a disabled branch");
    disabledScene.releaseSceneRoot();
    scene::Scene unattached;
    require(!unattached.hasExplicitMainEnvironment(), "Unattached scene should retain implicit default sky");
    unattached.setMainEnvironment(nullptr);
    require(!unattached.hasExplicitMainEnvironment(), "Renderer startup selection froze defaults before scene load");
    unattached.setSceneRoot(root);
    require(unattached.mainEnvironment() == ignored.get(), "Loaded scene Environment was not selected after unattached startup");
    unattached.releaseSceneRoot();
    auto survivingRoot = std::make_shared<scene::Node>("root retained after scene destruction");
    auto replacementRoot = std::make_shared<scene::Node>("replacement scene root");
    {
        scene::Scene temporary;
        temporary.setSceneRoot(survivingRoot);
        temporary.setSceneRoot(replacementRoot);
        require(!survivingRoot->scene(), "Replaced root retained its previous Scene back-pointer");
    }
    require(!replacementRoot->scene(), "Destroyed Scene left a dangling root back-pointer");

    scene::EnvironmentComponent schema;
    schema.deserialize(json::JSON(json::JsonObject{{"environmentImage",json::JSON("new.hdr")}}), directory);
    require(schema.environmentImage() == std::filesystem::absolute(directory / "new.hdr").lexically_normal().string(),
        "Environment image property alias was not loaded");
    schema.deserialize(json::JSON(json::JsonObject{{"equirectangularTexture",json::JSON("")}}), directory);
    require(schema.environmentImage().empty(), "Empty legacy HDR reference did not restore procedural sky");
    schema.setEnvironmentImage("previous.hdr");
    schema.deserialize(json::JSON(json::JsonObject{}), directory);
    require(schema.environmentImage().empty(), "Missing HDR reference retained a previous image");
}

void run(const std::filesystem::path& directory)
{
    using namespace bg2e;
    ambiguousPlayer();
    cameraSelection(directory);
    environmentSelection(directory);
    scene::RegisterComponent<CustomTransform> registration;
    auto root = std::make_shared<scene::Node>("Root with metadata");
    root->setSteady(true);
    auto custom = std::make_shared<CustomTransform>();
    custom->setTranslation(3, 4, 5);
    custom->setPriority(42);
    root->addComponent(custom);
    require(root->transform() == custom.get(), "Base component lookup lost a user subclass");
    auto cameraNode = std::make_shared<scene::Node>("Camera");
    auto camera = std::make_shared<scene::CameraComponent>();
    auto projection = std::make_shared<math::PerspectiveProjection>();
    projection->setFov(73);
    projection->setNear(0.37f);
    projection->setFar(789);
    camera->setProjection(projection);
    cameraNode->addComponent(camera);
    cameraNode->addComponent(new scene::OrbitCameraComponent());
    root->addChild(cameraNode);
    auto copy = root->clone();
    require(copy->identifier() != root->identifier() && copy->steady(), "Node clone identity/flags lost");
    require(copy->transform() != custom.get() && copy->transform()->priority() == 42,
        "Custom clone is shared or lost common metadata");
    copy->transform()->setTranslation(9, 8, 7);
    require(custom->translation() == glm::vec3(3, 4, 5), "Custom transform clone shares state");
    auto copiedCamera = copy->children().at(0)->camera();
    require(copiedCamera->projection() != projection.get(), "Camera clone shares its projection");
    copiedCamera->projection<math::PerspectiveProjection>()->setFov(41);
    require(projection->fov() == 73, "Changing a camera clone changed the original");
    auto optical = std::make_shared<math::OpticalProjection>();
    optical->setFrameSize(50);
    optical->setFocalLength(55);
    camera->setProjection(optical);
    auto opticalCopy = std::dynamic_pointer_cast<scene::CameraComponent>(camera->clone());
    opticalCopy->projection<math::OpticalProjection>()->setFocalLength(99);
    require(optical->focalLength() == 55, "Optical camera clone shares state");
    camera->setProjection(projection);

    auto invalid = std::make_shared<scene::Node>("Bad clone");
    auto sliced = std::make_shared<SlicedTransform>();
    invalid->addComponent(sliced);
    bool rejected = false;
    try
    {
        (void)invalid->clone();
    }
    catch (const std::logic_error&)
    {
        rejected = true;
    }
    require(rejected && sliced->ownerNode() == invalid.get(), "Sliced clone was accepted or changed its source");

    const auto path = directory / "composer-schema.json";
    // No engine, asset reads, device or GPU resources are needed for these hooks.
    for (unsigned cycle = 0; cycle < 3; ++cycle)
    {
        db::saveSceneReferences(root.get(), path);
        auto scene = db::loadScene(path);
        auto wrapper = scene->releaseSceneRoot();
        require(!scene->rootNode() && !wrapper->scene(), "Scene root ownership was not detached");
        require(wrapper->children().size() == 1, "A save introduced another top-level root");
        auto next = wrapper->children().front();
        wrapper->removeChild(next);
        require(!next->parent() && !next->scene(), "Editable root is still attached");
        require(next->name() == root->name() && next->steady() && next->children().size() == 1,
            "Repeated IO lost root metadata or nested a synthetic container");
        require(dynamic_cast<CustomTransform*>(next->transform()) && next->transform()->priority() == 42,
            "Schema factory lost the registered custom component");
        auto loadedProjection = next->children().front()->camera()->projection<math::PerspectiveProjection>();
        require(loadedProjection && loadedProjection->fov() == 73 && loadedProjection->near() == 0.37f &&
            loadedProjection->far() == 789, "Perspective camera parameters did not round-trip");
        root = std::move(next);
    }

    // Multi-root transfer retains the synthetic container rather than its raw Scene back-pointer.
    auto scene = std::make_shared<scene::Scene>();
    auto wrapper = std::make_shared<scene::Node>("Multiple roots");
    wrapper->addChild(root);
    wrapper->addChild(new scene::Node("Second root"));
    scene->setSceneRoot(wrapper);
    auto detached = scene->releaseSceneRoot();
    scene.reset();
    require(detached->children().size() == 2 && !detached->scene(), "Multi-root transfer lost content or kept a dangling Scene");
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 2 || !std::filesystem::is_directory(argv[1]))
        {
            throw std::invalid_argument("Usage: composer_schema_probe EXISTING_DISPOSABLE_DIRECTORY");
        }
        editableScenePreflight();
        editorVisibility();
        targetLookup();
        structuralEditing();
        propertyEditing();
        run(argv[1]);
        partialSave(argv[1]);
        std::cout << "Composer schema and clone checks passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
