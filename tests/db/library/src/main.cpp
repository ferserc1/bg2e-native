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

#include <bg2e/db/LibraryEditSession.hpp>
#include <bg2e/db/LibraryResourceManager.hpp>
#include <bg2e/db/image.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/utils/MaterialModifierDraft.hpp>
#include <bg2e/utils/utils.hpp>

#include <filesystem>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using namespace bg2e;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

struct Workspace {
    fs::path directory;

    Workspace()
    {
        do
        {
            directory = fs::temp_directory_path() / ("bg2e-library-test-" + utils::uniqueId());
        }
        while (!fs::create_directory(directory));
    }

    ~Workspace()
    {
        std::error_code error;
        fs::remove_all(directory, error);
    }
};

void testRoundTrip(const fs::path& fixture, const fs::path& directory)
{
    auto input = db::loadLibrary(fixture);
    require(input.warnings.empty() && input.library.root().size() == 1, "Fixture load failed");
    auto* plane = dynamic_cast<lib::ModelNode*>(input.library.findByIdPath("samples/plane"));
    auto* material = dynamic_cast<lib::MaterialNode*>(input.library.findByIdPath("samples/white"));
    require(plane && material, "Nodes missing from ID lookup");
    require(plane->hidden() && input.library.findByUuid(plane->uuid()) == plane, "Hidden model missing from lookup");
    require(plane->uuid().size() == 36 && plane->file().status() == lib::ResourceStatus::Available,
        "Expected a generated UUID and an available model");
    const auto planeUuid = plane->uuid();

    const auto output = directory / "relocated.json";
    require(db::saveLibrary(input.library, output).warnings.empty(), "Save produced unexpected warnings");
    auto restored = db::loadLibrary(output);
    require(restored.warnings.empty(), "Reopening produced unexpected warnings");
    const auto* group = restored.library.findByIdPath("samples");
    const auto* copy = dynamic_cast<const lib::ModelNode*>(restored.library.findByUuid(planeUuid));
    const auto* patch = dynamic_cast<const lib::MaterialNode*>(restored.library.findByIdPath("samples/white"));
    require(group && copy && patch, "Saved nodes missing");
    require(group->uuid() == "fba0f52c-faa4-49ad-8d88-c31e772e68ce", "Supplied UUID was not preserved");
    require(copy->metadata()->serialize() == plane->metadata()->serialize(), "Nested metadata changed");
    require(fs::file_size(copy->file().resolvedPath()) == fs::file_size(plane->file().resolvedPath()),
        "Model data did not survive relocation");
    const auto resourceDirectory = fs::absolute(directory / "relocated");
    const auto relative = copy->file().resolvedPath().lexically_relative(resourceDirectory);
    require(!relative.empty() && *relative.begin() != "..", "Model is outside the destination library");
    const auto* albedo = patch->textureReference("albedoTexture");
    const auto* roughness = patch->textureReference("roughnessTexture");
    require(albedo && roughness && !albedo->resolvedPath().empty() &&
        albedo->resolvedPath() == roughness->resolvedPath() &&
        albedo->resolvedPath() == patch->icon().resolvedPath(), "Shared image was not relocated consistently");

    base::MaterialAttributes attributes;
    attributes.setDoubleSided(true);
    require(patch->materialModifier().apply(attributes), "Restored modifier could not be applied");
    require(attributes.roughness() == 0.25f && !attributes.doubleSided(), "Patch values did not survive");

    // Exercise ingestion of an existing modifier, including its texture base path.
    material->setMaterialModifier(utils::MaterialModifier(
        R"({"metalness":0.5,"normalTexture":"white_texture.png","normalUV":1})",
        fixture.parent_path() / fixture.stem()));
    plane->setFile(lib::ResourceReference(directory / "missing.bg2"));
    const auto saved = db::saveLibrary(input.library, output);
    require(saved.warnings.size() == 1 && saved.warnings.front().property == "file",
        "Missing model did not produce the expected save warning");
    restored = db::loadLibrary(output);
    require(restored.warnings.empty(), "Blank resource should reload as unset");
    copy = dynamic_cast<const lib::ModelNode*>(restored.library.findByUuid(planeUuid));
    patch = dynamic_cast<const lib::MaterialNode*>(restored.library.findByIdPath("samples/white"));
    require(copy && copy->file().status() == lib::ResourceStatus::Unset, "Broken model was not cleared");
    require(patch && patch->materialModifier().apply(attributes) && attributes.metalness() == 0.5f &&
        attributes.normalTexture(), "Modifier set through C++ did not survive");
}

void testRecoverableInput(const fs::path& directory)
{
    const auto file = directory / "warnings.json";
    std::ofstream output(file);
    output << R"({
        "version":"9.0",
        "root":[
            {"type":"future"},
            {"type":"model","id":"same","uuid":"shared","file":"missing.bg2"},
            {"type":"material","id":"same","uuid":"shared",
             "materialModifier":{"albedoTexture":"missing.png","diffuse":"legacy.jpg","roughness":0}}
        ]
    })";
    output.close();

    auto loaded = db::loadLibrary(file);
    require(loaded.library.root().size() == 2 && loaded.warnings.size() == 6,
        "Expected version, type, resource and identity warnings");
    const auto& material = dynamic_cast<const lib::MaterialNode&>(loaded.library.root().at(1));
    const auto* albedo = material.textureReference("albedoTexture");
    require(albedo && albedo->status() == lib::ResourceStatus::Broken, "Broken texture diagnostic was lost");
    require(!material.materialModifier().changesTextureSource(0), "Broken texture would change the target");

    require(db::saveLibrary(loaded.library, file).warnings.size() == 4, "Expected broken resource and identity warnings");
    auto reopened = db::loadLibrary(file);
    require(reopened.warnings.size() == 2, "Only identity warnings should remain");
    const auto& patch = dynamic_cast<const lib::MaterialNode&>(reopened.library.root().at(1));
    require(!patch.textureReference("albedoTexture"), "Empty texture should reload as unset");
}

void testCatalogEditing(const fs::path& directory)
{
    lib::NodeHandle catalogSelection;
    {
        lib::Library catalog;
        auto& root = catalog.root();
        auto group = std::make_unique<lib::GroupNode>();
        group->setId("group");
        auto& first = group->children().append(std::make_unique<lib::ModelNode>());
        auto& second = group->children().append(std::make_unique<lib::MaterialNode>());
        root.append(std::move(group));
        const auto firstSelection = first.handle();
        const auto secondSelection = second.handle();

        require(first.uuid().size() == 36 && second.uuid().size() == 36,
            "New nodes are missing generated UUIDs");
        first.setId("same");
        second.setId("same");
        first.setUuid("shared");
        second.setUuid("shared");
        root.insert(0, std::make_unique<lib::ModelNode>()).setId("other");
        require(firstSelection.get() == &first && secondSelection.get() == &second,
            "Identifier edits and list insertion changed the selection targets");
        secondSelection.get()->setName("Selected material");
        require(first.name().empty(), "Editing a duplicate affected the wrong node");

        const auto file = directory / "edited.json";
        require(db::saveLibrary(catalog, file).warnings.size() == 2,
            "Duplicate IDs and UUIDs should warn on save");
        auto reopened = db::loadLibrary(file);
        const auto& children = static_cast<const lib::GroupNode&>(reopened.library.root().at(1)).children();
        require(reopened.warnings.size() == 2 && children.size() == 2 &&
            children.at(0).uuid() == "shared" && children.at(1).uuid() == "shared" &&
            children.at(1).name() == "Selected material", "Duplicate nodes and their edits did not persist");

        auto removed = root.remove(1);
        require(!firstSelection.get() && !secondSelection.get(), "Removing a group left descendant handles alive");
        root.append(std::move(removed));
        require(!firstSelection.get() && !secondSelection.get(), "Reinsertion revived invalidated handles");
        first.setUuid("");
        require(first.uuid().size() == 36 && catalog.findByUuid(first.uuid()) == &first,
            "Requesting a fresh UUID did not update lookup");
        const auto removedSelection = first.handle();
        auto detached = static_cast<lib::GroupNode&>(root.at(1)).children().remove(0);
        require(detached.get() == &first && !removedSelection.get(), "Removing a node left its handle alive");
        catalogSelection = second.handle();
        require(catalogSelection.get() == &second, "Reinserted node could not be selected");
    }
    require(!catalogSelection.get(), "Destroying the catalog left a handle alive");
}

void testMaterialModifierDraft(const fs::path& fixture, const fs::path& directory)
{
    using Draft = utils::MaterialModifierDraft;
    const Draft defaults;
    for (const auto& field : Draft::fields())
    {
        require(defaults.includes(field.name) && defaults.value(field.name), "Missing default field");
    }

    const auto assets = fixture.parent_path() / fixture.stem();
    Draft edit(utils::MaterialModifier(
        R"({"doubleSided":false,"roughness":0,"albedoUV":5,"metalness":null,"normalTexture":"white_texture.png"})",
        assets));
    require(edit.includes("doubleSided") && edit.includes("roughness") &&
        !edit.includes("metalness") && !edit.includes("albedoUV"), "Existing patch presence changed");
    require(!edit.setValue("albedoUV", uint32_t{2}) && !edit.setValue("roughness", true) &&
        !edit.setIncluded("unknown", true), "Draft accepted an unsupported edit");

    base::MaterialAttributes target;
    target.setDoubleSided(true);
    target.setRoughness(0.9f);
    target.setMetalness(0.2f);
    require(edit.setValue("metalness", 0.6f) && !edit.includes("metalness") &&
        edit.setIncluded("roughness", false), "Value assignment and inclusion are coupled");
    require(edit.modifier().apply(target) && !target.doubleSided() && target.roughness() == 0.9f &&
        target.metalness() == 0.2f && target.normalTexture() &&
        fs::path(target.normalTexture()->imageFilePath()) == assets / "white_texture.png",
        "Excluded fields or the existing texture base path changed");
    require(edit.setIncluded("roughness", true) && edit.setIncluded("metalness", true) &&
        edit.modifier().apply(target) && target.roughness() == 0.0f && target.metalness() == 0.6f,
        "Re-enabling a field did not restore its edited value");

    using Mode = base::MaterialAttributes::IndirectTextureMode;
    const auto shared = std::make_shared<base::Texture>(assets / "white_texture.png");
    target.setAlbedoTexture(shared);
    target.setAoTexture(shared);
    target.setAoUVSet(1);
    target.setAoChannel(2);
    target.setAoScale(glm::vec2{2.0f, 3.0f});
    for (const auto mode : {Mode::BakedAmbientOcclusion, Mode::BakedGlobalIllumination})
    {
        target.setIndirectTextureMode(mode);
        const Draft baked(target);
        require(!baked.includes("ambientOcclussion") && !baked.includes("ambientOcclussionUV") &&
            !baked.includes("ambientOcclussionChannel") && !baked.includes("ambientOcclussionScale") &&
            !baked.modifier().changesTextureSource(4) && baked.modifier().changesTextureSource(0),
            "Capturing a baked indirect slot affected ordinary material properties");
    }

    target.setIndirectTextureMode(Mode::AmbientOcclusion);
    const Draft captured(target);
    lib::Library catalog;
    auto material = std::make_unique<lib::MaterialNode>();
    material->setId("captured");
    material->setMaterialModifier(captured.modifier());
    catalog.root().append(std::move(material));
    const auto file = directory / "captured.json";
    require(db::saveLibrary(catalog, file).warnings.empty(), "Could not save captured material");
    auto restored = db::loadLibrary(file);
    require(restored.warnings.empty() && restored.library.root().size() == 1, "Could not load captured material");
    const auto& node = static_cast<const lib::MaterialNode&>(restored.library.root().at(0));
    const auto* albedo = node.textureReference("albedoTexture");
    const auto* ao = node.textureReference("ambientOcclussion");
    require(albedo && ao && !albedo->resolvedPath().empty() && ao->resolvedPath() == albedo->resolvedPath(),
        "Saved material did not retain a shared AO texture reference");
    base::MaterialAttributes reopened;
    require(node.materialModifier().apply(reopened) && reopened.roughness() == 0.0f &&
        reopened.metalness() == 0.6f && reopened.aoUVSet() == 1 && reopened.aoChannel() == 2 &&
        reopened.aoScale() == glm::vec2{2.0f, 3.0f}, "Captured material values changed on reopen");
}

bool unused(const db::LibraryResourceAnalysis& analysis, const fs::path& path)
{
    return std::ranges::any_of(analysis.unusedFiles, [&](const auto& file)
    {
        return file.path == path;
    });
}

template <typename Operation>
void requireFailure(Operation operation, const char* message)
{
    try
    {
        operation();
    }
    catch (const std::exception&)
    {
        return;
    }
    throw std::runtime_error(message);
}

void testPersistentEdits(const fs::path& fixture, const fs::path& directory)
{
    const auto sourceAssets = fixture.parent_path() / fixture.stem();
    const auto source = directory / "with deps.bg2";
    auto mesh = std::unique_ptr<db::Bg2Mesh>(db::loadMeshBg2(sourceAssets / "Plane.bg2"));
    mesh->materials.at(0).setAlbedoTexture(std::make_shared<base::Texture>(sourceAssets / "white_texture.png"));
    db::storeMeshBg2(source, mesh.get());
    require(db::meshTexturePaths(source).size() == 1, "Import fixture needs one model dependency");

    const auto file = directory / "editable.json";
    const auto root = directory / "editable";
    db::saveLibrary(lib::Library{}, file);
    fs::create_directory(root / "Occupied");
    std::ofstream(root / "Occupied" / "keep.txt") << "existing";
    db::LibraryEditSession session(file);
    db::LibraryNodeEdit edit;
    edit.name = "Group";
    edit.id = "group";
    const auto group = session.createGroup(std::nullopt, edit).added.at(0);
    const auto plan = session.planImport({{source, "Occupied"}, {source, "duplicate"}, {source, "duplicate"}, {source, {}}});
    require(plan.collisions().size() == 3 && plan.importCount() == 1, "Mixed import did not reject all collisions");
    require(session.planImport({{source, "OCCUPIED"}}).collisions().size() == std::size_t(fs::exists(root / "OCCUPIED")),
        "Import collision did not follow filesystem case rules");
    const auto differentlyCased = session.planImport({{source, "Batch"}, {source, "BATCH"}});
    require(differentlyCased.collisions().size() == (fs::exists(root / "OCCUPIED") ? 2 : 0),
        "Batch reservation did not follow filesystem case rules");
    const auto model = session.importModels(group, plan).added.at(0);
    const fs::path modelPath = fs::path("with deps") / "with deps.bg2";
    const fs::path texturePath = fs::path("with deps") / "white_texture.png";
    require(model.get()->id() == "WITH_DEPS" && model.get()->name() == "with deps" &&
        fs::exists(root / modelPath) && fs::exists(root / texturePath) && fs::exists(root / "Occupied" / "keep.txt"),
        "Import did not publish the named folder and dependencies");
    require(!fs::exists(root / "duplicate"), "Unconfirmed collision created a destination");

    db::LibraryNodeEdit update;
    update.uuid = "edited-uuid";
    update.hidden = true;
    update.metadata = json::JSON(json::JsonList{json::JSON(false), json::JSON(0)});
    const auto* original = model.get();
    session.updateNode(model, update);
    update.metadata.value()->listValue().clear();
    auto reopened = db::loadLibrary(file);
    require(model.get() == original && model.get()->metadata()->listValue().size() == 2 &&
        reopened.library.findByUuid("edited-uuid")->hidden(),
        "Confirmed edit failed to persist without changing the selection or retaining mutable input");

    update.name = "Unpublished";
    const auto failedPlan = session.planImport({{source, "Rollback"}});
    const auto backup = directory / "editable.backup";
    fs::rename(file, backup);
    fs::create_directory(file);
    std::ofstream(file / "obstruction") << "prevent publication";
    requireFailure([&] { session.updateNode(model, update); }, "Common edit should fail publication");
    requireFailure([&] { session.removeNodes({model}); }, "Removal should fail publication");
    requireFailure([&] { session.importModels(group, failedPlan); }, "Import should fail publication");
    require(model.get() == original && model.get()->name() == "with deps" &&
        session.library().findByIdPath("group/WITH_DEPS") == original && !fs::exists(root / "Rollback") &&
        fs::exists(root / "Occupied" / "keep.txt"), "Failed publication changed catalog state or existing resources");
    fs::remove(file / "obstruction");
    fs::remove(file);
    fs::rename(backup, file);
    const auto laterCollision = session.planImport({{source, "Later"}});
    fs::create_directory(root / "Later");
    std::ofstream(root / "Later" / "keep.txt") << "existing";
    requireFailure([&] { session.importModels(group, laterCollision); }, "New collision should reject import");
    require(fs::exists(root / "Later" / "keep.txt"), "Conflicting destination contents were changed");
    const auto damagedSource = directory / "damaged-source.bg2";
    std::ofstream(damagedSource) << "damaged";
    const auto damagedBatch = session.planImport({{source, "Valid staged model"}, {damagedSource, {}}});
    requireFailure([&] { session.importModels(group, damagedBatch); }, "Damaged model should reject staged import");
    require(!fs::exists(root / "Valid staged model") && !fs::exists(root / "damaged-source"),
        "An invalid batch left imported files");

    edit.id = "material";
    const auto material = session.createMaterial(std::nullopt, edit,
        utils::MaterialModifier(R"({"albedoTexture":"with deps/white_texture.png"})", root)).added.at(0);
    session.updateMaterial(material, utils::MaterialModifier(
        R"({"albedoTexture":"with deps/white_texture.png","roughness":0})", root));
    reopened = db::loadLibrary(file);
    const auto* persistedMaterial = dynamic_cast<const lib::MaterialNode*>(reopened.library.findByIdPath("material"));
    base::MaterialAttributes attributes;
    require(persistedMaterial && persistedMaterial->materialModifier().apply(attributes) &&
        attributes.roughness() == 0.0f, "Confirmed modifier update was not persisted");
    const auto iconName = fs::path("icon_" + material.get()->uuid() + ".png");
    const std::vector<uint8_t> firstIcon(128 * 128 * 4, 255);
    session.updateNodeIcon(material, firstIcon, 128, 128);
    auto icon = std::unique_ptr<base::Image>(db::loadImage(root / iconName));
    require(icon && icon->width() == 128 && icon->height() == 128 && icon->data()[0] == 255,
        "Generated icon must use the node UUID and requested dimensions in the resource root");
    const std::vector<uint8_t> replacementIcon(32 * 32 * 4, 64);
    session.updateNodeIcon(material, replacementIcon, 32, 32);
    icon.reset(db::loadImage(root / iconName));
    reopened = db::loadLibrary(file);
    const auto* nodeWithIcon = reopened.library.findByIdPath("material");
    require(nodeWithIcon && nodeWithIcon->icon().path() == iconName && icon &&
        icon->width() == 32 && icon->height() == 32 && icon->data()[0] == 64,
        "Regenerating an icon must overwrite the file under the same catalog reference");
    const auto reviewed = session.reviewRemoval({group, material});
    require(reviewed.removable.size() == 1 && reviewed.removable.at(0).get() == material.get() &&
        reviewed.nonemptyGroups.size() == 1 && reviewed.nonemptyGroups.at(0).get() == group.get(),
        "Removal review did not report the nonempty group");
    requireFailure([&] { session.removeNodes({group, material}); }, "Nonempty group was accepted for removal");
    session.removeNodes({model});
    auto analysis = db::LibraryResourceManager::analyze(file);
    require(!model.get() && fs::exists(root / modelPath) && unused(analysis, modelPath) &&
        !unused(analysis, texturePath), "Removed model files were deleted or a shared texture became unused");

    session.removeNodes(reviewed.removable);
    analysis = db::LibraryResourceManager::analyze(file);
    require(unused(analysis, modelPath) && unused(analysis, texturePath), "Unreferenced model files were not listed");
    const auto staleCleanup = db::LibraryResourceManager::createCleanupPlan(analysis, {modelPath, texturePath});
    const auto recovered = session.recoverModel(group, modelPath).added.at(0);
    require(recovered.get()->id() == "WITH_DEPS" && recovered.get()->name() == "with deps",
        "Recovered entry did not use the filename stem");
    require(!unused(db::LibraryResourceManager::analyze(file), texturePath), "Recovery did not protect sidecars");
    const auto staleResult = db::LibraryResourceManager::executeCleanup(staleCleanup);
    require(staleResult.deleted.empty() && staleResult.errors.size() == 2, "Cleanup removed recovered files");
    fs::remove(root / texturePath);
    require(db::LibraryResourceManager::analyze(file).missingResources == std::vector<fs::path>{texturePath},
        "Missing BG2 dependency was not reported by its relative path");
}

void testResourceWarnings(const fs::path& directory)
{
    const auto file = directory / "damaged.json";
    const auto root = directory / "damaged";
    fs::create_directory(root);
    std::ofstream(file) << R"({"root":[
        {"type":"model","id":"broken","file":"broken.bg2","icon":"missing.png"},
        {"type":"model","id":"missing","file":"missing.bg2"},
        {"type":"material","id":"missing_texture","materialModifier":{"normalTexture":"missing_normal.png"},
         "metadata":{"file":"metadata.bin"}}
    ]})";
    std::ofstream(root / "broken.bg2") << "damaged";
    std::ofstream(root / "metadata.bin") << "unreferenced";
    std::ofstream(root / "keep.bin") << "unselected";
    const auto analysis = db::LibraryResourceManager::analyze(file);
    require(analysis.missingResources == std::vector<fs::path>{"missing.bg2", "missing.png", "missing_normal.png"} &&
        analysis.warnings.size() >= 4, "Missing references or the damaged model were not reported");
    require(!unused(analysis, "broken.bg2") && unused(analysis, "metadata.bin") && unused(analysis, "keep.bin"),
        "Analysis mishandled the referenced broken model or interpreted metadata as dependencies");
    requireFailure([&] { db::LibraryResourceManager::createCleanupPlan(analysis, {"broken.bg2"}); },
        "Referenced model accepted for cleanup");
    const auto reviewed = db::LibraryResourceManager::createCleanupPlan(analysis, {"metadata.bin"});
    const auto result = db::LibraryResourceManager::executeCleanup(reviewed);
    require(result.errors.empty() && result.deleted == std::vector<fs::path>{"metadata.bin"} &&
        fs::exists(root / "keep.bin") && fs::exists(root / "broken.bg2"),
        "Cleanup did not honor the explicit selection with warnings present");
}

}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 2, "Usage: test_library FIXTURE_PATH");
        const Workspace workspace;
        testRoundTrip(fs::absolute(argv[1]), workspace.directory);
        testRecoverableInput(workspace.directory);
        testCatalogEditing(workspace.directory);
        testMaterialModifierDraft(fs::absolute(argv[1]), workspace.directory);
        testPersistentEdits(fs::absolute(argv[1]), workspace.directory);
        testResourceWarnings(workspace.directory);
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
