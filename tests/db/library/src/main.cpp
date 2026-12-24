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
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/db/LibraryPrefab.hpp>
#include <bg2e/json/JsonParser.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/db/LibraryResourceManager.hpp>
#include <bg2e/db/image.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/utils/MaterialModifierDraft.hpp>
#include <bg2e/utils/utils.hpp>

#include <filesystem>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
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
    const std::vector<db::LibraryWarning> expected{
        {"", "version", "Attempting to load library version 9.0"},
        {"", "type", "Skipping library node with missing or unsupported type: future"},
        {"shared", "file", "Broken file reference: missing.bg2"},
        {"shared", "materialModifier.albedoTexture", "Broken materialModifier.albedoTexture reference: missing.png"},
        {"shared", "uuid", "Duplicate UUID shared; UUID lookup is ambiguous"},
        {"shared", "id", "Duplicate sibling ID same; ID path lookup is ambiguous"}
    };
    const auto sameWarning = [](const db::LibraryWarning& a, const db::LibraryWarning& b)
    {
        return a.nodeUuid == b.nodeUuid && a.property == b.property && a.message == b.message;
    };
    require(std::ranges::equal(loaded.warnings, expected, sameWarning), "Load diagnostic details or order changed");
    const auto& material = dynamic_cast<const lib::MaterialNode&>(loaded.library.root().at(1));
    const auto* albedo = material.textureReference("albedoTexture");
    require(albedo && albedo->status() == lib::ResourceStatus::Broken, "Broken texture diagnostic was lost");
    require(!material.materialModifier().changesTextureSource(0), "Broken texture would change the target");

    const auto saved = db::saveLibrary(loaded.library, file);
    require(std::equal(saved.warnings.begin(), saved.warnings.end(), expected.begin() + 2, expected.end(), sameWarning),
        "Save diagnostic details or order changed");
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

fs::path createTexturedModel(const fs::path& fixture, const fs::path& directory)
{
    const auto sourceAssets = fixture.parent_path() / fixture.stem();
    const auto source = directory / "with deps.bg2";
    auto mesh = std::unique_ptr<db::Bg2Mesh>(db::loadMeshBg2(sourceAssets / "Plane.bg2"));
    mesh->materials.at(0).setAlbedoTexture(std::make_shared<base::Texture>(sourceAssets / "white_texture.png"));
    db::storeMeshBg2(source, mesh.get());
    std::ifstream saved(source, std::ios::binary);
    std::string marker(4, ' ');
    saved.seekg(-4, std::ios::end);
    saved.read(marker.data(), marker.size());
    require(saved && marker == "endf", "BG2 export must stop at the end block");
    require(db::meshTexturePaths(source).size() == 1, "Import fixture needs one model dependency");

    return source;
}

std::string readBytes(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    require(input.good(), "Cannot read standalone fixture");
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void testStandalonePackages(const fs::path& fixture)
{
    const Workspace first;
    const Workspace second;
    const auto extractedA = first.directory / "extracted";
    const auto extractedB = second.directory / "extracted";
    std::string texture;
    fs::path sourceDirectory;
    {
        const Workspace origin;
        sourceDirectory = origin.directory;
        const auto source = createTexturedModel(fixture, origin.directory);
        texture = readBytes(origin.directory / "white_texture.png");
        const auto file = origin.directory / "web.json";
        db::saveLibrary(lib::Library{}, file);
        {
            db::LibraryEditSession session(file);
            const auto plan = session.planImport({{source, "First plane"}, {source, "Second plane"}});
            require(plan.importCount() == 2 && plan.collisions().empty(), "Repeated sources must remain independent");
            const auto result = session.importModels(std::nullopt, plan);
            require(result.added.size() == 2 && result.warnings.empty(), "Unexpected standalone import result");
        }

        const auto reopened = db::loadLibrary(file);
        const auto& catalog = reopened.library;
        require(reopened.warnings.empty() && catalog.root().size() == 2 && !catalog.findByIdPath("drawables"),
            "Standalone import changed the catalog structure or emitted warnings");
        const auto* a = dynamic_cast<const lib::ModelNode*>(catalog.findByIdPath("FIRST_PLANE"));
        const auto* b = dynamic_cast<const lib::ModelNode*>(catalog.findByIdPath("SECOND_PLANE"));
        require(a && b && a->file().path() == fs::path("First plane") / source.filename() &&
            b->file().path() == fs::path("Second plane") / source.filename(), "Standalone package layout changed");
        const auto bytes = readBytes(file);
        require(bytes.find("@library/") == std::string::npos, "Standalone catalog contains a logical reference");
        require(db::saveLibrary(catalog, file).warnings.empty() && readBytes(file) == bytes,
            "Saving an unchanged standalone catalog changed its bytes or warnings");
        fs::copy(a->file().resolvedPath().parent_path(), extractedA, fs::copy_options::recursive);
        fs::copy(b->file().resolvedPath().parent_path(), extractedB, fs::copy_options::recursive);
    }

    require(!fs::exists(sourceDirectory), "Source fixtures remained accessible after extraction");
    for (const auto& package : {extractedA, extractedB})
    {
        const auto model = package / "with deps.bg2";
        const auto dependencies = db::meshTexturePaths(model);
        require(dependencies.size() == 1 && fs::is_regular_file(dependencies.front()) &&
            fs::canonical(dependencies.front()) == fs::canonical(package) / "white_texture.png" &&
            readBytes(dependencies.front()) == texture, "Extracted model lost its private texture");
    }
}

void testPersistentEdits(const fs::path& fixture, const fs::path& directory)
{
    const auto source = createTexturedModel(fixture, directory);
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

    edit.id = "middle";
    const auto middle = session.createGroup(group, edit).added.at(0);
    edit.id = "last";
    const auto last = session.createGroup(group, edit).added.at(0);
    const auto* middleNode = middle.get();
    const auto* lastNode = last.get();
    const auto& siblings = dynamic_cast<const lib::GroupNode&>(*group.get()).children();
    update.name = "Unpublished";
    const auto failedPlan = session.planImport({{source, "Rollback"}});
    const auto backup = directory / "editable.backup";
    fs::rename(file, backup);
    fs::create_directory(file);
    std::ofstream(file / "obstruction") << "prevent publication";
    requireFailure([&] { session.updateNode(model, update); }, "Common edit should fail publication");
    requireFailure([&] { session.removeNodes({last, model}); }, "Removal should fail publication");
    require(siblings.size() == 3 && &siblings.at(0) == original && &siblings.at(1) == middleNode &&
        &siblings.at(2) == lastNode && model.get() == original && middle.get() == middleNode && last.get() == lastNode,
        "Failed noncontiguous removal changed sibling order, addresses or handles");
    requireFailure([&] { session.importModels(group, failedPlan); }, "Import should fail publication");
    require(model.get() == original && model.get()->name() == "with deps" &&
        session.library().findByIdPath("group/WITH_DEPS") == original && !fs::exists(root / "Rollback") &&
        fs::exists(root / "Occupied" / "keep.txt"), "Failed publication changed catalog state or existing resources");
    fs::remove(file / "obstruction");
    fs::remove(file);
    fs::rename(backup, file);
    session.removeNodes({last, middle});
    require(!last.get() && !middle.get() && model.get() == original && siblings.size() == 1 &&
        &siblings.at(0) == original, "Committed removal invalidated the wrong selections");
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

void testSharedImports(const fs::path& fixture)
{
    const Workspace scratch;
    const auto root = scratch.directory / "sdk";
    const auto file = scratch.directory / "sdk.json";
    fs::create_directory(root);
    std::ofstream(file) << R"({"fileType":"vwgl::library","version":"1.2","root":[
        {"type":"group","id":"models","metadata":{}}
    ]})";
    const auto initial = db::LibrarySnapshot::open(file);
    db::LibraryEditSession editor(initial);
    const auto parent = editor.handle(editor.library().root().at(0));
    fs::create_directory(scratch.directory / "house");
    const auto door = createTexturedModel(fixture, scratch.directory / "house");
    fs::copy(door.parent_path(), scratch.directory / "office", fs::copy_options::recursive);
    const auto office = scratch.directory / "office" / door.filename();
    const auto texture = db::meshTexturePaths(office).at(0);
    const auto explicitPlan = editor.planImport({{door, "Door"}, {door, "Door"}});
    db::LibraryEditSession another(initial);
    requireFailure([&]
    {
        another.importModels(std::nullopt, explicitPlan);
    }, "Another editor accepted a plan from the same catalog");
    const auto added = editor.importModels(parent, explicitPlan).added;
    const auto modelFile = [](const lib::NodeHandle& handle)
    {
        return dynamic_cast<const lib::ModelNode&>(*handle.get()).file().resolvedPath();
    };
    require(added.size() == 2 && added[0].get()->id() == "DOOR" && added[1].get()->id() == "DOOR_2" &&
        !modelFile(added[0]).empty() && modelFile(added[0]) == modelFile(added[1]) &&
        !editor.library().findByIdPath("drawables"), "Explicit models lost their entries or duplicated geometry");
    requireFailure([&]
    {
        editor.importModels(parent, explicitPlan);
    }, "A committed plan was accepted twice");

    const auto link = db::LibraryGeometryUse{{}, {}, editor.snapshot(), "models/DOOR_2"};
    const auto plan = editor.planPrefab({{door, "Door"}, link, {office, "Door"},
        {office.parent_path() / "." / office.filename(), "Different appearance"}});
    require(plan.modelIdPaths() == std::vector<std::string>{
        "models/DOOR", "models/DOOR_2", "drawables/DOOR", "drawables/DOOR"},
        "Shared lookup merged independent paths or lost aliases and repeated uses");
    const auto makePrefab = [](const db::LibraryImportPlan& input)
    {
        json::JsonList nodes;
        for (const auto& id : input.modelIdPaths())
        {
            auto instance = json::JSON(json::JsonObject{{"type", json::JSON("DrawableInstance")},
                {"path", json::JSON("@library/" + id)}});
            nodes.push_back(json::JSON(json::JsonObject{{"components", json::JSON(json::JsonList{instance})}}));
        }
        return db::LibraryPrefabImport{"Assembly", json::JSON(json::JsonObject{{"scene", json::JSON(nodes)}}), {}};
    };
    auto prefab = makePrefab(plan);
    prefab.sidecars.emplace("images/patch.png", texture);
    const auto previous = editor.snapshot();
    const auto before = readBytes(file);
    const auto folders = [&]
    {
        return std::distance(fs::directory_iterator(root), fs::directory_iterator{});
    };
    const auto count = folders();
    // Force metadata validation to fail after both branches and packages are installed.
    parent.get()->metadata()->objectValue()["invalid"] = nullptr;
    requireFailure([&]
    {
        editor.importPrefab(parent, plan, prefab);
    }, "Invalid metadata should abort publication");
    parent.get()->metadata()->objectValue().erase("invalid");
    require(editor.snapshot() == previous && readBytes(file) == before && folders() == count &&
        !editor.library().findByIdPath("drawables") && !editor.library().findByIdPath("models/ASSEMBLY") &&
        editor.library().findByIdPath("models/DOOR") == added[0].get(), "Failed publication left partial changes");

    const auto selected = editor.importPrefab(parent, plan, prefab).added.at(0);
    const auto document = modelFile(selected);
    const db::LibraryResolver catalog(editor.snapshot());
    const auto original = catalog.modelFile("drawables/DOOR");
    require(original != modelFile(added[0]) && catalog.node("drawables").hidden() &&
        catalog.node("drawables/DOOR").hidden() && document == catalog.prefabFile("models/ASSEMBLY") &&
        fs::is_regular_file(document.parent_path() / "images/patch.png") &&
        readBytes(document).find("@library/drawables/DOOR") != std::string::npos &&
        readBytes(file).find(scratch.directory.string()) == std::string::npos, "Incomplete SDK prefab package");

    const auto repeated = editor.planPrefab({{office, "Door"}, {original, "Registered"}});
    require(repeated.modelIdPaths() == std::vector<std::string>{"drawables/DOOR", "drawables/DOOR"},
        "Repeated physical sources failed to reuse the registered original");
    const auto timestamp = fs::last_write_time(texture);
    const auto image = readBytes(texture);
    std::ofstream(texture, std::ios::binary).put(static_cast<char>(image.at(0) ^ 1)).write(image.data() + 1, image.size() - 1);
    fs::last_write_time(texture, timestamp);
    requireFailure([&]
    {
        editor.importPrefab(parent, repeated, makePrefab(repeated));
    }, "Same-size texture change went undetected");
    const auto changed = editor.planPrefab({{office, "Door"}});
    require(changed.modelIdPaths().at(0) == "drawables/DOOR_2", "Changed dependency reused an old package");
    std::ofstream(texture, std::ios::binary).write(image.data(), image.size());

    uint64_t revision = 2;
    db::LibraryGeometryUse live{door, "Live", {}, {}, "document-a/owner", revision, [&]
    {
        return revision;
    }};
    auto other = live;
    other.liveIdentity = "document-b/owner";
    const auto livePlan = editor.planPrefab({live, live, other});
    require(livePlan.modelIdPaths() == std::vector<std::string>{"drawables/LIVE", "drawables/LIVE", "drawables/LIVE_2"},
        "Independent live resources were identified by their export path");
    ++revision;
    requireFailure([&]
    {
        editor.importPrefab(parent, livePlan, makePrefab(livePlan));
    }, "Stale geometry revision was accepted");

    db::LibraryNodeEdit duplicate;
    duplicate.id = "drawables";
    editor.createGroup(std::nullopt, duplicate);
    live.revision = revision;
    requireFailure([&]
    {
        (void)editor.planPrefab({live});
    }, "Ambiguous reserved group was hijacked");
    require(catalog.modelFile("drawables/DOOR") == original && fs::is_regular_file(original),
        "An unrelated edit invalidated a previously published package");
}

void testPrefabConversion(const fs::path& fixture)
{
    const Workspace scratch;
    const auto catalogPath = scratch.directory / "destination.json";
    db::saveLibrary(lib::Library{}, catalogPath);
    db::LibraryEditSession editor(db::LibrarySnapshot::open(catalogPath));
    const auto source = scratch.directory / "source";
    fs::create_directories(source / "door");
    createTexturedModel(fixture, source / "door");
    fs::copy(source / "door", source / "window", fs::copy_options::recursive);
    const auto file = source / "source.json";
    std::ofstream(file) << R"({"mainCamera":"root","mainPlayer":"door","scene":[
        {"type":"Node","name":"Assembly","id":"root","children":[
            {"id":"door","components":[{"type":"Transform"},{"type":"Drawable","path":"door/with deps.bg2"}]},
            {"components":[{"type":"DrawableInstance","path":"door/with deps.bg2",
                "submeshes":[{"visible":false,"material":{"roughness":0,"albedoTexture":"window/white_texture.png"}}]}]},
            {"components":[{"type":"Drawable","path":"window/with deps.bg2"}]},
            {"components":[{"type":"DrawableInstance","path":"window/with deps.bg2"}]},
            {"components":[{"type":"DrawableInstance","path":"window/with deps.bg2"}]}
        ]}
    ]})";
    const auto original = readBytes(file);
    const db::LibraryResolver external(nullptr, file);
    db::LibraryPrefab::importFile(editor, std::nullopt, file, external, "Assembly");
    const db::LibraryResolver catalog(editor.snapshot());
    const auto& group = dynamic_cast<const lib::GroupNode&>(catalog.node("drawables"));
    require(group.children().size() == 2 && original == readBytes(file), "Prefab export changed the source or duplicated models");
    const auto prefab = catalog.prefabFile("ASSEMBLY");
    const auto saved = db::LibraryPrefab::readDocument(prefab);
    const auto bytes = saved->serialize();
    require(bytes.find("mainCamera") == std::string::npos && bytes.find("mainPlayer") == std::string::npos &&
        bytes.find("door/with deps.bg2") == std::string::npos &&
        fs::is_regular_file(prefab.parent_path() / "assets/1.png"), "Prefab retained scene paths or document selections");
    const auto analysis = db::LibraryResourceManager::analyze(catalogPath);
    require(!unused(analysis, (prefab.parent_path() / "assets/1.png").lexically_relative(catalogPath.parent_path() / "destination")),
        "Prefab sidecar was offered for cleanup");
    fs::rename(source, scratch.directory / "removed-source");
    auto mixed = db::LibraryPrefab::readDocument(prefab);
    auto& assembly = mixed->objectValue().at("scene")->listValue().at(0)->objectValue();
    assembly["type"] = json::JSON("FutureGroup");
    auto& parts = assembly.at("children")->listValue().at(0)->objectValue().at("components")->listValue();
    parts.insert(parts.begin(), json::JSON(json::JsonObject{{"type", json::JSON("UnavailablePlugin")},
        {"nodeId", json::JSON("external")}}));
    const auto recovered = db::LibraryPrefab::instantiate(catalog, "ASSEMBLY", {}, {}, mixed);
    require(recovered && recovered->children().size() == 5 && recovered->children()[0]->transform() &&
        recovered->children()[0]->drawableInstance() && recovered->children()[4]->drawableInstance(),
        "An unsupported prefab record discarded valid siblings or descendants");

    auto first = db::LibraryPrefab::instantiate(catalog, "ASSEMBLY", {}, {}, saved);
    auto second = db::LibraryPrefab::instantiate(catalog, "ASSEMBLY", {}, {}, saved);
    require(saved->serialize() == bytes && first->children().size() == 5 && first->identifier() != second->identifier() &&
        first->children()[0]->identifier() != second->children()[0]->identifier() &&
        first->children()[0]->orderedComponents().at(0)->typeName() == "Transform",
        "Repeated expansion reused IDs, changed input or reordered components");
    for (size_t i = 0; i < first->children().size(); ++i)
    {
        auto* instance = first->children()[i]->drawableInstance();
        require(instance && !first->children()[i]->drawable() &&
            instance->resourcePath() == first->children()[i < 2 ? 0 : 2]->drawableInstance()->resourcePath(),
            "Prefab did not map each placement to its registered original");
    }
    const auto* copy = first->children()[1]->drawableInstance();
    require(!copy->submeshVisibility(0) && copy->effectiveMaterial(0).roughness() == 0,
        "An authored instance overlay was lost");

    const auto remote = scratch.directory / "remote.json";
    db::saveLibrary(lib::Library{}, remote);
    db::LibraryEditSession destination(db::LibrarySnapshot::open(remote));
    requireFailure([&]
    {
        db::LibraryPrefab::importFile(destination, std::nullopt, prefab, external, "Foreign");
    }, "Foreign links were resolved without their source catalog");
    db::LibraryPrefab::importFile(destination, std::nullopt, prefab, catalog, "Foreign");
    const db::LibraryResolver foreign(destination.snapshot());
    const auto imported = db::LibraryPrefab::instantiate(foreign, "FOREIGN");
    require(imported->children().size() == 5 &&
        imported->children()[0]->drawableInstance()->resourcePath() != first->children()[0]->drawableInstance()->resourcePath() &&
        imported->children()[0]->drawableInstance()->resourcePath() == imported->children()[1]->drawableInstance()->resourcePath(),
        "Source catalog conversion did not create independent destination geometry");

    const auto input = scratch.directory / "other.json";
    std::ofstream(input) << R"({"scene":[{"components":[{"type":"DemoPlugin","path":"@library/untouched"},
        {"type":"TextFonts","fonts":[{"path":"sample.ttf","notices":["OFL.txt"]}]}]}]})";
    std::ofstream(scratch.directory / "sample.ttf") << "font";
    std::ofstream(scratch.directory / "OFL.txt") << "license";
    db::LibraryPrefab::importFile(editor, std::nullopt, input, external, "Plugin");
    const auto plugin = db::LibraryResolver(editor.snapshot()).prefabFile("PLUGIN");
    require(readBytes(plugin).find("@library/untouched") != std::string::npos &&
        fs::exists(plugin.parent_path() / "assets/1.ttf") && fs::exists(plugin.parent_path() / "assets/2.txt"),
        "Conversion rewrote plugin data or skipped font dependencies");

    const auto committed = editor.snapshot();
    for (const auto* invalid : {R"({"scene":[]})", R"({"scene":[{"children":true}]})",
        R"({"scene":[{"components":[{"type":"GeometryBuilderComponent"}]}]})",
        R"({"scene":[{"id":"a","components":[{"type":"DemoPlugin","targetNodeId":"a"}]}]})",
        R"({"scene":[{"components":[{"type":"DrawableInstance","path":"@library/ASSEMBLY"}]}]})",
        R"({"scene":[{"components":[{"type":"Drawable","path":"other.json"}]}]})",
        R"({"scene":[{"components":[{"type":"Transform"},{"type":"Transform"}]}]})",
        R"({"scene":[{}]} trailing)"})
    {
        std::ofstream(input) << invalid;
        requireFailure([&]
        {
            db::LibraryPrefab::importFile(editor, std::nullopt, input, catalog, "Invalid");
        }, "Invalid or recursive prefab was published");
        require(editor.snapshot() == committed, "Invalid prefab changed the catalog");
    }
}

void testLogicalReferences(const fs::path& fixture, const fs::path& directory)
{
    const auto file = directory / "project.json";
    const auto root = directory / "project";
    fs::create_directories(root / "assets");
    const auto model = createTexturedModel(fixture, root / "assets");
    std::ofstream(root / "tree.json") << R"({"scene":[]})";
    std::ofstream(file) << R"({
        "fileType":"vwgl::library","version":"1.2","root":[
            {"type":"group","id":"models","children":[{"type":"group","id":"other"}]},
            {"type":"group","id":"models","hidden":true,"children":[
                {"type":"model","id":"Door","uuid":"door-uuid","file":"assets/with deps.bg2"},
                {"type":"model","id":"alias","file":"assets/with deps.bg2"},
                {"type":"model","id":"tree","file":"tree.json"},
                {"type":"model","id":"outside","file":"../project.json"},
                {"type":"model","id":"missing","file":"missing.bg2"},
                {"type":"model","id":"missing","file":"assets/with deps.bg2"},
                {"type":"group","id":"wrong"},
                {"type":"model","id":"wrong","file":"assets/with deps.bg2"}
            ]},
            {"type":"material","id":"paint","materialModifier":{
                "roughness":0,"albedoTexture":"assets/white_texture.png"}},
            {"type":"group","children":[]}
        ]})";
    const auto loaded = db::loadLibrary(file);
    require(loaded.library.hasUniqueIdPath("models/Door") && !loaded.library.hasUniqueIdPath("models/wrong") &&
        !loaded.library.hasUniqueIdPath("models/missing") && !loaded.library.hasUniqueIdPath("absent"),
        "Ambiguity must count complete paths, including wrong-type matches");
    const auto document = directory / "external.json";
    const db::LibraryResolver resolver(db::LibrarySnapshot::open(file), document);
    require(resolver.node("models/Door").uuid() == "door-uuid" &&
        resolver.modelFile("models/Door") == model && resolver.modelFile("models/alias") == model &&
        resolver.prefabFile("models/tree") == root / "tree.json", "Typed catalog lookup changed ID semantics");
    for (const auto* id : {"models/door", "door-uuid", "models/Door/with deps.bg2", "models/missing",
        "models/wrong", "models/tree", "models/outside", "paint", "models", "", "/models/Door",
        "models//Door", "models/./Door", "models/../Door", "models/Door/", "models\\Door"})
    {
        requireFailure([&] { resolver.modelFile(id); }, "Invalid model ID, type or resource was accepted");
    }
    requireFailure([&] { resolver.prefabFile("models/Door"); }, "BG2 accepted as a prefab");
    requireFailure([&] { resolver.materialModifier("models/Door"); }, "BG2 accepted as a material");
    base::MaterialAttributes attributes;
    require(resolver.materialModifier("paint").apply(attributes) && attributes.roughness() == 0 &&
        attributes.albedoTexture() && attributes.albedoTexture()->imageFilePath() == root / "assets/white_texture.png",
        "Runtime modifier did not resolve its catalog texture");

    auto schema = json::JsonParser(R"({"scene":[
        {"name":"owner","components":[{"type":"Drawable","path":"@library/models/Door"}]},
        {"name":"copy","components":[{"type":"DrawableInstance","path":"@library/models/alias"}]}
    ]})").parse();
    const auto original = schema->serialize();
    auto graph = scene::Scene::deserialize(schema, directory, resolver);
    const auto& nodes = graph->rootNode()->children();
    auto* owner = nodes.at(0)->drawable();
    auto* instance = nodes.at(1)->drawableInstance();
    require(owner && instance && owner->resourcePath() == model && instance->resourcePath() == model &&
        schema->serialize() == original, "Scene loading lost ownership or modified its input");
    require(owner->serializeReferences(root)->objectValue().at("path")->stringValue() == "@library/models/Door" &&
        instance->serializeReferences(root)->objectValue().at("path")->stringValue() == "@library/models/alias",
        "Reference serialization lost distinct authored IDs");

    const auto record = schema->objectValue().at("scene")->listValue().at(1);
    const auto known = resolver.sceneReferences(record, directory);
    require(known.models == std::vector<fs::path>{model} && known.warnings.empty(),
        "CPU dependency inspection disagrees with scene loading");
    const auto unknown = db::LibraryResolver::forDocument(document).sceneReferences(record, directory);
    require(unknown.models.empty() && unknown.warnings.size() == 1, "Unknown document used an unrelated catalog");
    for (const auto& text : {document.string(), std::string("copy"), std::string("DrawableInstance.path"),
        std::string("@library/models/alias"), std::string("source catalog")})
    {
        require(unknown.warnings.front().find(text) != std::string::npos, "Incomplete unresolved reference diagnostic");
    }
    const db::LibraryResolver external(nullptr, document);
    auto unresolved = scene::Scene::deserialize(json::JSON(json::JsonObject{
        {"scene", json::JSON(json::JsonList{record})}}), directory, external);
    auto* pending = unresolved->rootNode()->children().at(0)->drawableInstance();
    require(pending && pending->resourcePath().empty() &&
        pending->serializeReferences(root)->objectValue().at("path")->stringValue() == "@library/models/alias",
        "Unresolved instance lost the authored link or treated it as a file");
    requireFailure([&] { scene::Scene::deserialize(schema, directory, external); },
        "External owner resolved without a source catalog");
    const auto ordinary = json::JsonParser(R"({"components":[
        {"type":"Drawable","path":"local.bg2"},
        {"type":"Environment","equirectangularTexture":"@library/image.hdr"},
        {"type":"Custom","path":"@library/models/Door"}
    ]})").parse();
    const auto local = resolver.sceneReferences(ordinary, directory);
    require(local.models == std::vector<fs::path>{directory / "local.bg2"} &&
        local.files.back() == directory / "@library/image.hdr", "Lookup rewrote unrelated fields");
}

void testApplicationLibrary(const fs::path& directory)
{
    // A package check owns a MainLoop without ever initializing its window.
    {
        app::MainLoop loop("org.bg2e.tests.headless", app::ApplicationMode::Standalone);
        require(app::MainLoop::current() == &loop, "Missing application context");
    }
    require(!app::MainLoop::current(), "Headless shutdown retained the application context");

    const auto file = directory / "library.json";
    const auto resources = directory / "library";
    requireFailure([&] { db::LibrarySnapshot::open(file); }, "Missing SDK catalog was accepted");
    require(!fs::exists(file) && !fs::exists(resources), "SDK lookup created a catalog");
    fs::create_directory(resources);
    std::ofstream(file) << R"({"root":[]})";
    requireFailure([&] { db::LibrarySnapshot::open(file); }, "Unmarked SDK catalog was accepted");
    std::ofstream(file) << R"({"fileType":"vwgl::library","version":"1.2","root":[
        {"type":"group","id":"models","metadata":{"labels":["original"]}}
    ]})";

    const auto initial = db::LibrarySnapshot::open(file);
    db::LibraryEditSession editor(initial);
    const auto& group = editor.library().root().at(0);
    const auto selection = editor.handle(group);
    auto reader = initial->read();
    auto& independent = reader.library.root().at(0);
    require(&independent != &group && independent.uuid() == group.uuid(), "Snapshot lost catalog identity");
    independent.metadata()->objectValue().at("labels")->listValue().clear();
    require(group.metadata()->objectValue().at("labels")->listValue().size() == 1 &&
        initial->read().library.root().at(0).metadata()->objectValue().at("labels")->listValue().size() == 1,
        "A reader modified shared snapshot metadata");

    db::LibraryNodeEdit edit;
    edit.id = "renamed";
    editor.updateNode(selection, edit);
    const auto committed = editor.snapshot();
    require(committed != initial && initial->read().library.findByIdPath("models") &&
        committed->read().library.findByIdPath("renamed") && selection.get() == &group,
        "Publication did not isolate old readers from the committed catalog");
    fs::rename(file, directory / "library.backup");
    fs::create_directory(file);
    std::ofstream(file / "obstruction") << "prevent publication";
    requireFailure([&] { editor.removeNodes({selection}); }, "Unexpected SDK publication success");
    require(editor.snapshot() == committed && selection.get() == &group &&
        committed->read().library.findByIdPath("renamed"), "Rollback changed the committed SDK snapshot");
}

void testSharedReview(const fs::path& fixture)
{
    const Workspace scratch;
    const auto content = scratch.directory / "content";
    const auto file = content / "library/library.json";
    const auto root = content / "library/library";
    fs::create_directories(root / "assets");
    fs::create_directories(content / "scene/start");
    const auto original = createTexturedModel(fixture, root / "assets");
    std::ofstream(file) << R"({"fileType":"vwgl::library","version":"1.2","root":[
        {"type":"group","id":"models","hidden":true,"children":[
            {"type":"model","id":"door","file":"assets/with deps.bg2"}]},
        {"type":"model","id":"assembly","file":"assembly.json"},
        {"type":"model","id":"dynamic","file":"assets/with deps.bg2"}
    ]})";
    const auto prefab = root / "assembly.json";
    const auto scene = content / "scene/start/start.json";
    const auto link = R"({"scene":[{"components":[{"type":"DrawableInstance","path":"@library/models/door"}]}]})";
    std::ofstream(prefab) << link;
    std::ofstream(scene) << link;
    std::ofstream(root / "unused.bin") << "unused";
    using Manager = db::LibraryResourceManager;
    const auto scenes = content / "scene";
    Manager::verifyPackage(file, scenes);
    const auto texture = root / "assets/white_texture.png";
    fs::rename(texture, root / "withheld.png");
    requireFailure([&]
    {
        Manager::verifyPackage(file, scenes);
    }, "Packaging accepted a filtered BG2 dependency");
    fs::rename(root / "withheld.png", texture);
    std::ofstream(scene) << R"({"scene":[{"components":[{"type":"DrawableInstance","path":"@library/models"}]}]})";
    requireFailure([&]
    {
        Manager::verifyPackage(file, scenes);
    }, "Packaging accepted a group in a scene model slot");
    std::ofstream(scene) << link;
    const auto review = Manager::analyzeShared(file);
    require(!review.cleanupBlocked && unused(review, "unused.bin") && !unused(review, "assets/white_texture.png") &&
        review.entriesWithoutKnownCallers == std::vector<std::string>{"assembly", "dynamic"},
        "Review confused dynamically addressable entries with unused files");
    const auto stale = Manager::createCleanupPlan(review, {"unused.bin"});
    std::ofstream(root / "unused.bin") << "changed after review";
    require(Manager::executeCleanup(stale).deleted.empty(), "Changed file was deleted by a stale review");
    const auto plan = Manager::createCleanupPlan(Manager::analyzeShared(file), {"unused.bin"});
    std::ofstream(prefab) << R"({"scene":[{"components":[{"type":"DrawableInstance","path":"@library/assembly"}]}]})";
    requireFailure([&]
    {
        Manager::verifyPackage(file, scenes);
    }, "Packaging accepted a recursive prefab");
    const auto cycle = Manager::analyzeShared(file);
    require(cycle.cleanupBlocked && cycle.unusedFiles.empty() &&
        std::any_of(cycle.warnings.begin(), cycle.warnings.end(), [](const auto& warning)
        {
            return warning.find("cycle") != std::string::npos;
        }), "Cyclic prefab allowed destructive cleanup");
    require(Manager::executeCleanup(plan).deleted.empty() && fs::exists(root / "unused.bin"),
        "Stale plan bypassed incomplete dependency inspection");
    std::ofstream(prefab) << link;
    db::LibraryEditSession editor(db::LibrarySnapshot::open(file));
    const auto group = editor.handle(*editor.library().findByIdPath("models"));
    const auto rename = editor.updateNode(group, {.id = "renamed"});
    const auto reported = [&](const fs::path& caller)
    {
        return std::any_of(rename.warnings.begin(), rename.warnings.end(), [&](const auto& warning)
        {
            return warning.message.find(caller.string()) != std::string::npos &&
                warning.message.find("@library/models/door") != std::string::npos;
        });
    };
    require(reported(scene) && reported(prefab) && Manager::analyzeShared(file).cleanupBlocked,
        "Group rename did not report both broken dependents");
    editor.updateNode(group, {.id = "models"});
    const auto removed = editor.removeNodes({editor.handle(*editor.library().findByIdPath("models/door"))});
    require(!removed.warnings.empty() && fs::is_regular_file(original),
        "Removing a linked entry lost the original or omitted dependent warnings");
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
        testStandalonePackages(fs::absolute(argv[1]));
        testPersistentEdits(fs::absolute(argv[1]), workspace.directory);
        testLogicalReferences(fs::absolute(argv[1]), workspace.directory);
        testSharedImports(fs::absolute(argv[1]));
        testPrefabConversion(fs::absolute(argv[1]));
        testApplicationLibrary(workspace.directory);
        testSharedReview(fs::absolute(argv[1]));
        testResourceWarnings(workspace.directory);
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
