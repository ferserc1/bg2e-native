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

#include <workspaces/volume/ViewportGestures.hpp>

#include <bg2e/app/OffscreenApplication.hpp>
#include <bg2e/db/image.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/db/mesh_obj.hpp>
#include <bg2e/geobuild/RegionPicking.hpp>
#include <bg2e/geobuild/OperandPicking.hpp>
#include <bg2e/db/scene.hpp>
#include <bg2e/geobuild/SurfaceVertices.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>
#include <bg2e/scene/Scene.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <limits>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;
using namespace bg2e::scene;
namespace fs = std::filesystem;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

Node* findNamed(Node& node, const std::string& name)
{
    if (node.name() == name)
    {
        return &node;
    }
    for (const auto& child : node.children())
    {
        if (auto* found = findNamed(*child, name))
        {
            return found;
        }
    }
    return nullptr;
}

Node& named(Node& node, const std::string& name)
{
    auto* found = findNamed(node, name);
    require(found != nullptr, "Fixture node not found");
    return *found;
}

void save(Node& root, draw::Engine& engine, const fs::path& path)
{
    db::SceneSaveReport report;
    const auto saved = db::saveScene(&root, engine, path, nullptr, report);
    if (!saved || !report.warnings.empty())
    {
        throw std::runtime_error("Incomplete scene save: " + report.error +
            (report.warnings.empty() ? "" : report.warnings.front()));
    }
}

fs::path checkSceneReference(const fs::path& scene)
{
    const auto document = db::readSceneDocument(scene);
    const auto root = json::ObjectReader(document).getArray("scene").value().getObject(0).value();
    const auto node = root.getString("name") == "Split wall" ? root :
        root.getArray("children").value().getObject(0).value();
    const auto components = node.getArray("components").value();
    bool builderFound = false;
    fs::path model;
    for (std::size_t i = 0; i < components.size(); ++i)
    {
        const auto component = components.getObject(i).value();
        if (component.getString("type") == "GeometryBuilderComponent")
        {
            builderFound = component.getInteger<int>("schemaVersion") == 1;
        }
        if (component.getString("type") == "Drawable")
        {
            const fs::path path(component.getString("path").value());
            require(!path.is_absolute() && !path.empty(), "Scene model reference must be relative");
            model = (scene.parent_path() / path).lexically_normal();
        }
    }
    require(builderFound && fs::is_regular_file(model), "Missing builder or baked model reference");
    std::cout << "scene " << scene << '\n' << "model " << model << '\n';
    return model;
}

void checkModel(const fs::path& path, const draw::Drawable& original)
{
    const std::unique_ptr<db::Bg2Mesh> model(db::loadMeshBg2(path));
    require(model && model->mesh && model->mesh->submeshes.size() == 3, "Expected three baked submeshes");
    require(model->submeshNames[1] == "Brick" && model->submeshNames[2] == "Stone", "Submesh labels changed");
    require(model->materials[1].roughness() == 0.25f && model->materials[2].roughness() == 0.75f,
        "Material finishes changed");
    const auto& expected = *original.mesh();
    for (std::size_t slot = 0; slot < expected.submeshes.size(); ++slot)
    {
        const auto before = expected.submeshes[slot];
        const auto after = model->mesh->submeshes[slot];
        require(before.indexCount == after.indexCount, "Submesh triangle count changed");
        for (std::uint32_t i = 0; i < before.indexCount; ++i)
        {
            const auto& a = expected.vertices.at(expected.indices.at(before.firstIndex + i));
            const auto& b = model->mesh->vertices.at(model->mesh->indices.at(after.firstIndex + i));
            // BG2 stores V as 1 - V in binary32. Round-tripping that
            // convention can change the last few bits near zero.
            require(a.position == b.position && glm::length(a.texCoord0 - b.texCoord0) < 1e-6f &&
                glm::length(a.texCoord1 - b.texCoord1) < 1e-6f, "Owner-local position or UV changed");
        }
    }

    const auto textures = db::meshTexturePaths(path);
    require(!textures.empty(), "Missing texture dependency");
    for (const auto& texture : textures)
    {
        const auto resolved = (texture.is_absolute() ? texture : path.parent_path() / texture).lexically_normal();
        const auto relative = resolved.lexically_relative(path.parent_path());
        require(!relative.empty() && !relative.is_absolute() && *relative.begin() != "..",
            "Texture dependency points outside the model package");
        const std::unique_ptr<base::Image> image(db::loadImage(resolved));
        require(image && image->width() == 2 && image->height() == 2, "Cannot reopen checker texture");
        std::cout << "texture " << resolved << '\n';
    }
}

void addCamera(Node& root, const glm::vec3& center)
{
    auto camera = std::make_shared<Node>("Camera");
    camera->addComponent(std::make_shared<TransformComponent>());
    camera->addComponent(std::make_shared<CameraComponent>());
    camera->camera()->setProjection(new math::PerspectiveProjection());
    auto orbit = std::make_shared<OrbitCameraComponent>();
    orbit->setCenter(center);
    orbit->setRotation({15.0f, 20.0f});
    orbit->setDistance(10.0f);
    orbit->setWheelSpeed(0.4f);
    camera->addComponent(orbit);
    root.addChild(camera);
    orbit->update(0.0f);
}

void runProbe(draw::Engine& engine, const fs::path& output)
{
    Node root("Fixture");
    auto wall = std::make_shared<Node>("Split wall");
    root.addChild(wall);
    auto builder = std::make_shared<GeometryBuilderComponent>();
    wall->addComponent(builder);
    auto placement = glm::mat4(1.0f);
    placement[3] = {7, 2, 3, 1};
    wall->addComponent(std::make_shared<TransformComponent>(placement));
    addCamera(root, glm::vec3(placement[3]));

    Recipe recipe;
    Primitive box{.label = "Wall"};
    box.localTransform[0][0] = 6;
    box.localTransform[1][1] = 3;
    box.localTransform[2][2] = 0.3f;
    const auto wallId = recipe.add(box).value();
    Primitive cutter{.label = "Through opening"};
    cutter.localTransform[1][1] = 4;
    const auto cutId = recipe.add(cutter, BooleanOperation::Subtract).value();
    const auto revision = extractLogicalRegions(std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe)));
    const auto surface = bakeSurfaceVertices(revision, placement);
    SurfaceGroups groups(revision);
    const auto brick = groups.createGroup("Brick").value();
    const auto stone = groups.createGroup("Stone").value();
    std::vector<RegionId> fronts;
    for (RegionId id = 0; id < revision->regions.size(); ++id)
    {
        const auto& region = revision->regions[id];
        if (region.source.operandId == wallId && region.source.patch == SourcePatch::PositiveZ)
        {
            fronts.push_back(id);
        }
    }
    require(fronts.size() == 2, "Expected two disconnected wall fronts");
    require(groups.assign(*revision, std::span(fronts).first(1), brick), "Assign brick");
    require(groups.assign(*revision, std::span(fronts).last(1), stone), "Assign stone");
    const auto published = builder->publish(recipe, surface, groups, engine);
    require(published.ok(), published.message.c_str());
    auto drawable = wall->drawable()->drawable();

    const auto checker = output / "source-checker.png";
    constexpr std::array<std::uint8_t, 16> pixels{255, 255, 255, 255, 0, 0, 0, 255,
        0, 0, 0, 255, 255, 255, 255, 255};
    db::saveImage(checker, pixels.data(), 2, 2, 4);
    drawable->material(1).setAlbedoTexture(std::make_shared<base::Texture>(checker));
    drawable->material(1).setRoughness(0.25f);
    drawable->material(2).setRoughness(0.75f);
    drawable->updateMaterials();

    const auto original = output / "original" / "wall.json";
    save(root, engine, original);
    checkModel(checkSceneReference(original), *drawable);
    const auto originalScene = db::readSceneDocument(original)->serialize();
    const auto blocked = output / "save-as";
    std::ofstream(blocked) << "block parent directory creation";
    require(fs::is_regular_file(blocked), "Could not stage save failure");
    const auto saveAs = blocked / "wall.json";
    db::SceneSaveReport failure;
    require(!db::saveScene(&root, engine, saveAs, nullptr, failure) && !failure.error.empty(),
        "Expected Save As failure");
    require(fs::is_regular_file(original) && !fs::exists(saveAs), "Failed save changed the scene paths");
    require(db::readSceneDocument(original)->serialize() == originalScene, "Failed Save As changed the original scene");
    require(fs::remove(blocked), "Could not remove fixture blocker");
    save(root, engine, saveAs);
    checkModel(checkSceneReference(saveAs), *drawable);

    const auto moved = output / "relocated";
    fs::rename(blocked, moved);
    const auto movedScene = moved / "wall.json";
    const auto movedModel = checkSceneReference(movedScene);
    checkModel(movedModel, *drawable);
    const auto reopened = db::loadScene(movedScene, engine);
    auto& loadedWall = named(*reopened->rootNode(), wall->name());
    const auto* loadedBuilder = loadedWall.getComponent<GeometryBuilderComponent>();
    const auto* loadedCutter = loadedBuilder ? loadedBuilder->recipe().find(cutId) : nullptr;
    require(loadedBuilder && loadedBuilder->recipeDiagnostic().empty() && loadedCutter &&
        loadedCutter->operation == BooleanOperation::Subtract &&
        loadedBuilder->surfaceGroups().assignments.size() == 2, "Authored builder data changed");
    require(loadedWall.transform() && loadedWall.transform()->matrix() == placement, "Node placement changed");
    require(loadedWall.drawable() && loadedWall.drawable()->resourcePath() == movedModel &&
        loadedWall.drawable()->drawable() && loadedWall.drawable()->drawable()->isLoaded(),
        "Scene did not load the relocated baked model");

    const auto standalone = output / "standalone" / "wall.bg2";
    require(db::exportDrawableModelBg2(standalone, engine, wall.get()), "Standalone export failed");
    std::cout << "standalone " << standalone << '\n';
    checkModel(standalone, *drawable);

    Node empty("Empty builder");
    empty.addComponent(std::make_shared<GeometryBuilderComponent>());
    addCamera(empty, glm::vec3(0.0f));
    const auto emptyFile = output / "empty" / "empty.json";
    save(empty, engine, emptyFile);
    const auto emptyScene = db::loadScene(emptyFile, engine);
    auto& emptyNode = named(*emptyScene->rootNode(), empty.name());
    require(emptyNode.getComponent<GeometryBuilderComponent>() && !emptyNode.drawable(), "Empty builder acquired geometry");
    for (const auto& entry : fs::recursive_directory_iterator(emptyFile.parent_path()))
    {
        require(entry.path().extension() != ".bg2", "Empty builder wrote a baked model");
    }
}

std::shared_ptr<const LogicalRegions> evaluateRegions(const Recipe& recipe)
{
    return extractLogicalRegions(std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe)));
}

std::vector<RegionId> faceRegions(const LogicalRegions& revision, PrimitiveId operand, SourcePatch patch)
{
    std::vector<RegionId> result;
    for (RegionId i = 0; i < revision.regions.size(); ++i)
    {
        const auto& source = revision.regions[i].source;
        if (source.operandId == operand && source.patch == patch)
        {
            result.push_back(i);
        }
    }
    require(!result.empty(), "Expected at least one region for the source patch");
    return result;
}

Primitive box(std::string name, glm::vec3 size)
{
    return {.label = std::move(name), .localTransform = glm::scale(glm::mat4(1), size)};
}

glm::mat4 placement(glm::vec3 position)
{
    return glm::translate(glm::mat4(1), position);
}

std::shared_ptr<Node> addBuilder(Node& root, const char* name, glm::vec3 position)
{
    auto node = std::make_shared<Node>(name);
    node->addComponent(std::make_shared<TransformComponent>(placement(position)));
    node->addComponent(std::make_shared<GeometryBuilderComponent>());
    root.addChild(node);
    return node;
}

void publish(Node& node, const Recipe& recipe, const SurfaceVertices& surface, const SurfaceGroups& groups,
    draw::Engine& engine)
{
    const auto published = node.getComponent<GeometryBuilderComponent>()->publish(recipe, surface, groups, engine);
    require(published.ok(), published.message.c_str());
}

glm::vec2 frontUv(const draw::Drawable::Mesh& mesh, glm::vec3 point)
{
    const auto vertex = std::ranges::find_if(mesh.vertices, [&](const auto& v)
    {
        return glm::length(v.position - point) < 1e-6f && v.normal.z > 0.999f;
    });
    require(vertex != mesh.vertices.end(), "The wall corner lost its front UV");
    return vertex->texCoord0;
}

ViewportRayInput frontRay(Node& node, float x, float y)
{
    const auto world = node.worldMatrix();
    const auto target = glm::vec3(world * glm::vec4(x, y, 0, 1));
    ViewportRayInput ray;
    ray.viewportSize = {200, 200};
    ray.cursor = {100, 100};
    ray.view = glm::lookAt(glm::dvec3(target) + glm::dvec3(0, 0, 5), glm::dvec3(target), glm::dvec3(0, 1, 0));
    ray.projection = glm::orthoRH_ZO(-1.0, 1.0, -1.0, 1.0, 0.1, 20.0);
    ray.builderToWorld = glm::dmat4(world);
    return ray;
}

void checkCurvedUv(const SurfaceVertices& surface, std::span<const RegionId> regions)
{
    for (const auto region : regions)
    {
        glm::vec2 lower(std::numeric_limits<float>::infinity());
        glm::vec2 upper(-std::numeric_limits<float>::infinity());
        for (const auto triangle : surface.revision->regions.at(region).triangles)
        {
            for (std::size_t corner = 0; corner < 3; ++corner)
            {
                const auto& uv = surface.vertices.at(surface.indices.at(3 * triangle + corner)).texCoord0;
                require(std::isfinite(uv.x) && std::isfinite(uv.y), "Non-finite curved UV");
                lower = glm::min(lower, uv);
                upper = glm::max(upper, uv);
            }
        }
        require(upper.x - lower.x > 0.1f && upper.y - lower.y > 0.1f, "Curved region has collapsed UVs");
    }
}

void runIndustrial(draw::Engine& engine, const fs::path& output, const fs::path& referencePath)
{
    Node root("Industrial volume fixture");
    root.setDrawableCacheContext(engine.createDrawableCache());
    auto reference = std::make_shared<Node>("Imported OBJ reference");
    reference->addComponent(std::make_shared<TransformComponent>(
        placement({0, 0.35f, -1.f}) * glm::scale(glm::mat4(1), glm::vec3(6.5f, 0.35f, 0.7f))));
    const auto imported = db::loadDrawableObj(referencePath, engine);
    require(imported && imported->isLoaded(), "Could not import the reference OBJ and its MTL");
    reference->addComponent(std::make_shared<DrawableComponent>(imported));
    root.addChild(reference);
    addCamera(root, {0, 1.5f, 0});
    auto* orbit = named(root, "Camera").getComponent<OrbitCameraComponent>();
    orbit->setDistance(16.0f);
    orbit->update(0.0f);

    const auto wall = addBuilder(root, "Split wall", {-3, 1.5f, 0});
    Recipe split;
    const auto seed = split.add(box("Wall", {6, 3, 0.3f})).value();
    const auto through = split.add(box("Full-height opening", {1, 4, 1}), BooleanOperation::Subtract).value();
    const auto splitRegions = evaluateRegions(split);
    auto groups = SurfaceGroups(splitRegions);
    const auto splitSurface = bakeSurfaceVertices(splitRegions, wall->worldMatrix());
    const auto fronts = faceRegions(*splitRegions, seed, SourcePatch::PositiveZ);
    require(fronts.size() == 2, "The full-height opening did not split the front");
    require(!pickRegion(splitRegions, frontRay(*wall, 0, 0)), "The full-height opening is occluded");
    const auto operands = std::make_shared<const OperandRevision>(split);
    const auto hits = pickOperands(operands, frontRay(*wall, 0, 0));
    bg2e_composer::workspaces::volume::OperandCycle cycle;
    require(hits && hits->hits.size() == 2, "Expected both overlapping operands at the opening");
    const auto ray = frontRay(*wall, 0, 0);
    const auto first = cycle.click(ray, *hits);
    const auto second = cycle.click(ray, *hits);
    require(first && second && first != second && cycle.click(ray, *hits) == first, "Operand cycling did not wrap");

    publish(*wall, split, splitSurface, groups, engine);
    const auto handle = wall->drawable()->resourceHandle();
    auto replica = std::make_shared<Node>("Wall instance");
    replica->addComponent(std::make_shared<TransformComponent>(placement({-3, 1.5f, -4})));
    auto instance = std::make_shared<DrawableInstanceComponent>();
    replica->addComponent(instance);
    root.addChild(replica);
    require(instance->setResource(*handle.context(), handle).ok(), "Could not bind the wall instance");
    auto overrideMaterial = instance->effectiveMaterial(0);
    overrideMaterial.setRoughness(0.875f);
    instance->setMaterial(overrideMaterial, 0);
    instance->loadResources(engine);

    const auto brick = groups.createGroup("Brick").value();
    const auto stone = groups.createGroup("Stone").value();
    const auto jambs = faceRegions(*splitRegions, through, SourcePatch::PositiveX);
    require(groups.assign(*splitRegions, fronts, brick) && groups.assign(*splitRegions, jambs, stone),
        "Could not assign two disconnected fronts to one material and finish the jamb");
    publish(*wall, split, splitSurface, groups, engine);
    require(instance->submeshesCount() == 3 && instance->effectiveMaterial(0).roughness() == 0.875f,
        "Growing the owner lost its instance override");
    require(instance->effectiveMaterial(2).roughness() == wall->drawable()->drawable()->material(2).roughness(),
        "The appended instance slot did not use the owner defaults");

    auto extraJamb = faceRegions(*splitRegions, through, SourcePatch::NegativeX);
    require(groups.assign(*splitRegions, extraJamb, stone), "Could not finish the second jamb");
    publish(*wall, split, splitSurface, groups, engine);
    require(instance->submeshesCount() == 3 && instance->effectiveMaterial(0).roughness() == 0.875f,
        "Equal-count replacement changed instance appearance");
    auto fewer = groups;
    require(fewer.removeGroup(stone), "Could not set up slot truncation");
    publish(*wall, split, splitSurface, fewer, engine);
    require(instance->submeshesCount() == 2 && instance->retainedMaterialCount() == 2 &&
        instance->effectiveMaterial(0).roughness() == 0.875f, "Shrinking did not truncate the instance slots");
    publish(*wall, split, splitSurface, groups, engine);
    require(handle == wall->drawable()->resourceHandle() && instance->resourceHandle() == handle &&
        handle.context()->queryUsage(handle).sceneInstances == 1, "Owner or instance identity changed");

    const auto window = addBuilder(root, "Window wall", {2.625f, 1.5f, 0});
    Recipe windowRecipe;
    const auto windowSeed = windowRecipe.add(box("Wall", {6, 3, 0.3f})).value();
    const auto opening = windowRecipe.add(box("Window opening", {1.5f, 1.25f, 1}), BooleanOperation::Subtract).value();
    auto column = Primitive{.label = "Cylinder", .kind = PrimitiveKind::Cylinder};
    column.localTransform = placement({-2.25f, -0.1f, 0.25f}) * glm::scale(glm::mat4(1), glm::vec3(0.7f, 2.3f, 0.7f));
    const auto cylinder = windowRecipe.add(column).value();
    auto cap = Primitive{.label = "Sphere", .kind = PrimitiveKind::Sphere};
    cap.localTransform = placement({2.15f, 0.55f, 0.26f}) * glm::scale(glm::mat4(1), glm::vec3(0.9f));
    const auto sphere = windowRecipe.add(cap).value();
    auto windowRegions = evaluateRegions(windowRecipe);
    require(faceRegions(*windowRegions, windowSeed, SourcePatch::PositiveZ).size() == 1,
        "The ordinary window fragmented the front");
    require(!pickRegion(windowRegions, frontRay(*window, 0, 0)), "The window opening is occluded");
    SurfaceGroups windowGroups(windowRegions);
    const auto curves = windowGroups.createGroup("Curved metal").value();
    const auto trim = windowGroups.createGroup("Window trim").value();
    const auto columnSides = faceRegions(*windowRegions, cylinder, SourcePatch::CylinderSide);
    const auto sphereFaces = faceRegions(*windowRegions, sphere, SourcePatch::SphereExterior);
    const auto windowJambs = faceRegions(*windowRegions, opening, SourcePatch::PositiveX);
    require(windowGroups.assign(*windowRegions, columnSides, curves) &&
        windowGroups.assign(*windowRegions, sphereFaces, curves) && windowGroups.assign(*windowRegions, windowJambs, trim),
        "Could not finish the curved faces and window");
    const auto initialWindowSurface = bakeSurfaceVertices(windowRegions, window->worldMatrix());
    checkCurvedUv(initialWindowSurface, columnSides);
    checkCurvedUv(initialWindowSurface, sphereFaces);
    publish(*window, windowRecipe, initialWindowSurface, windowGroups, engine);
    const auto previousWindow = window->drawable()->drawable();
    require(previousWindow->submeshesCount() == 3, "Expected three slots on initial window wall");
    const glm::vec3 corner{3, 1.5f, 0.15f};
    const auto uv = frontUv(*previousWindow->mesh(), corner);
    window->transform()->setMatrix(placement({3, 1.5f, 0}));
    require(frontUv(*window->drawable()->drawable()->mesh(), corner) == uv, "Moving the wall moved its attached UVs");
    require(windowGroups.removeGroup(trim), "Could not remove the window finish before regeneration");
    const auto savedWindowGroups = windowGroups.save(windowRecipe);
    auto resizedOpening = windowRecipe.find(opening)->primitive;
    resizedOpening.localTransform[0][0] = 1.7f;
    require(windowRecipe.replace(opening, resizedOpening), "Could not resize the ordinary window");
    windowRegions = evaluateRegions(windowRecipe);
    require(faceRegions(*windowRegions, windowSeed, SourcePatch::PositiveZ).size() == 1,
        "Resizing the window fragmented its front");
    windowGroups = SurfaceGroups::restore(windowRegions, windowRecipe, savedWindowGroups);
    publish(*window, windowRecipe, bakeSurfaceVertices(windowRegions, window->worldMatrix()), windowGroups, engine);
    require(window->drawable()->drawable()->submeshesCount() == 2, "Window wall failed to shrink its slot table");
    const auto aligned = frontUv(*window->drawable()->drawable()->mesh(), corner);
    require(glm::length(aligned - uv - glm::vec2(0.375f, 0)) < 1e-5f,
        "Geometric regeneration did not realign UVs in world space");

    const auto checker = output / "checker.png";
    constexpr std::array<std::uint8_t, 16> pixels{255, 255, 255, 255, 55, 62, 70, 255, 55, 62, 70, 255, 255, 255, 255, 255};
    db::saveImage(checker, pixels.data(), 2, 2, 4);
    const auto drawable = wall->drawable()->drawable();
    drawable->material(1).setAlbedoTexture(std::make_shared<base::Texture>(checker));
    drawable->material(1).setRoughness(0.25f);
    drawable->material(2).setRoughness(0.75f);
    drawable->material(2).setAlbedo(base::Color{0.32f, 0.43f, 0.55f});
    window->drawable()->drawable()->material(1).setAlbedo(base::Color{0.53f, 0.32f, 0.20f});
    window->drawable()->drawable()->updateMaterials();
    drawable->updateMaterials();

    const auto sceneFile = output / "industrial" / "industrial.json";
    save(root, engine, sceneFile);
    const auto reloaded = db::loadScene(sceneFile, engine);
    require(reloaded && Scene::sceneHasCamera(reloaded->rootNode()), "Composer fixture did not retain a camera");
    auto& reopenedWall = named(*reloaded->rootNode(), "Split wall");
    auto& reopenedWindow = named(*reloaded->rootNode(), "Window wall");
    auto* reopenedInstance = named(*reloaded->rootNode(), "Wall instance").drawableInstance();
    require(reopenedWall.getComponent<GeometryBuilderComponent>()->surfaceGroups().assignments.size() >= 4 &&
        reopenedWindow.getComponent<GeometryBuilderComponent>()->recipe().operands().size() == 4,
        "Native reopen lost the builder recipes or assignments");
    require(reopenedInstance && reopenedInstance->resourcesLoaded() &&
        reopenedInstance->resourceHandle() == reopenedWall.drawable()->resourceHandle() &&
        reopenedInstance->effectiveMaterial(0).roughness() == 0.875f &&
        named(*reloaded->rootNode(), "Imported OBJ reference").drawable()->resourcesLoaded(),
        "Native reopen lost the independent appearance or imported reference");
    require(reopenedWall.worldMatrix()[3].z == reopenedWindow.worldMatrix()[3].z &&
        reopenedWall.drawable()->resourceHandle() != reopenedWindow.drawable()->resourceHandle(),
        "The reopened walls did not remain independently editable and coplanar");
    auto* reopenedBuilder = reopenedWall.getComponent<GeometryBuilderComponent>();
    auto reopenedRecipe = reopenedBuilder->recipe();
    const auto reopenedRegions = evaluateRegions(reopenedRecipe);
    const auto reopenedGroups = SurfaceGroups::restore(reopenedRegions, reopenedRecipe, reopenedBuilder->surfaceGroups());
    for (const auto region : faceRegions(*reopenedRegions, seed, SourcePatch::PositiveZ))
    {
        require(reopenedGroups.assignments().at(region) == brick, "The disconnected fronts lost their shared finish");
    }
    auto cutter = reopenedRecipe.find(through)->primitive;
    cutter.localTransform[0][0] = 1.125f;
    require(reopenedRecipe.replace(through, cutter), "The reloaded cutter was not editable");
    const auto editedRegions = evaluateRegions(reopenedRecipe);
    auto editedGroups = SurfaceGroups::restore(editedRegions, reopenedRecipe, reopenedBuilder->surfaceGroups());
    publish(reopenedWall, reopenedRecipe, bakeSurfaceVertices(editedRegions, reopenedWall.worldMatrix()), editedGroups, engine);
    require(reopenedBuilder->recipe().find(through)->primitive.localTransform[0][0] == 1.125f &&
        reopenedInstance->effectiveMaterial(0).roughness() == 0.875f, "C++ re-edit lost the instance material");

    const auto standalone = output / "standalone" / "wall.bg2";
    require(db::exportDrawableModelBg2(standalone, engine, wall.get()), "Standalone wall export failed");
    checkModel(standalone, *drawable);
    Node empty("Empty scene");
    addCamera(empty, {0, 0, 0});
    const auto emptyPath = output / "empty" / "empty.json";
    save(empty, engine, emptyPath);
    auto modelOnly = std::make_shared<Node>("Imported standalone wall");
    const auto standaloneDrawable = db::loadDrawableBg2(standalone, engine);
    require(standaloneDrawable && standaloneDrawable->isLoaded() && standaloneDrawable->submeshesCount() == 3,
        "Could not independently import the standalone wall");
    modelOnly->addComponent(std::make_shared<DrawableComponent>(standaloneDrawable));
    empty.addChild(modelOnly);
    require(modelOnly->worldMatrix() == glm::mat4(1), "Standalone wall retained its scene placement");
    std::cout << "industrial scene " << sceneFile << '\n'
        << "standalone " << standalone << '\n' << "empty scene " << emptyPath << '\n';
}

class Probe final : public app::DrawOffscreenApplicationDelegate {
  public:
    explicit Probe(fs::path output, fs::path reference = {})
        : _output(std::move(output)), _reference(std::move(reference))
    {
    }

    void initConfig(int, char**, app::DrawOffscreenApplicationConfig& config) override
    {
        config.extent = {8, 8};
        config.createDepthImage = false;
    }

    void init(draw::Engine* engine, gpu::OffscreenSurface*) override
    {
        if (_reference.empty())
        {
            runProbe(*engine, _output);
        }
        else
        {
            runIndustrial(*engine, _output, _reference);
        }
    }

    void render(const draw::FrameContext&) override
    {
    }

    bool continueRendering() const override
    {
        return false;
    }

  private:
    fs::path _output, _reference;
};

}

int main(int argc, char** argv)
{
    const bool industrial = argc == 4 && std::string_view(argv[1]) == "--industrial";
    if (argc != 2 && !industrial)
    {
        std::cerr << "Usage: geobuild_interoperability [--industrial] NEW_OUTPUT_DIRECTORY [REFERENCE_OBJ]\n";
        return 2;
    }
    const auto output = fs::absolute(argv[industrial ? 2 : 1]).lexically_normal();
    require(fs::create_directory(output), "Use a new output directory inside an existing parent");
    bg2e::app::OffscreenApplication app;
    app.init(0, nullptr, "bg2e.geobuild.interoperability", std::make_shared<Probe>(output, industrial ? fs::absolute(argv[3]) : fs::path{}));
    return app.run();
}
