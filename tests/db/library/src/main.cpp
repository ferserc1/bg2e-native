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

#include <bg2e/db/library.hpp>
#include <bg2e/utils/utils.hpp>

#include <filesystem>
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

}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 2, "Usage: test_library FIXTURE_PATH");
        const Workspace workspace;
        testRoundTrip(fs::absolute(argv[1]), workspace.directory);
        testRecoverableInput(workspace.directory);
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
