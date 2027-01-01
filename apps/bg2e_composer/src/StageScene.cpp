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

#include <bg2e/scene/PrimitiveDrawableComponent.hpp>
#include "StageScene.hpp"
#include "ImportRequest.hpp"

#include <bg2e/base/Color.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/manipulation/SelectableComponent.hpp>
#include <bg2e/manipulation/GizmoComponent.hpp>
#include <bg2e/db/scene.hpp>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/db/LibraryPrefab.hpp>
#include <bg2e/db/detail/EditableScene.hpp>
#include <bg2e/app/MessageBox.hpp>
#include <bg2e/db/scene_path.hpp>
#include <bg2e/db/scene_save_dialog.hpp>
#include <bg2e/db/image.hpp>
#include <bg2e/db/scene_bg2.hpp>
#include <bg2e/db/scene_gltf.hpp>
#include <bg2e/db/mesh_obj.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/geo/cone.hpp>
#include <bg2e/geo/cube.hpp>
#include <bg2e/geo/cylinder.hpp>
#include <bg2e/geo/plane.hpp>
#include <bg2e/geo/sphere.hpp>
#include <bg2e/geo/torus.hpp>
#include <bg2e/math/projections.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/detail/ProjectSceneHost.hpp>
#include <bg2e/scene/ComponentEditing.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/scene/UserInterfaceComponent.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <bg2e/scene/LightComponent.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <bg2e/scene/TextFontComponent.hpp>
#include <bg2e/scene/BoundingBox.hpp>
#include <bg2e/scene/FindCameraVisitor.hpp>
#include <bg2e/scene/UpdateVisitor.hpp>
#include <bg2e/scene/ChainJoint.hpp>
#include <bg2e/utils/SceneCameraUtils.hpp>

#include <exception>
#include <cmath>
#include <span>
#include <set>
#include <stdexcept>
#include <utility>
#include <algorithm>
#include <cctype>
#include <cstdio>

namespace bg2e_composer {
namespace {
// Cube index ranges follow +Z, -Z, +X, -X, -Y, +Y.
constexpr const char* cubeNames[] = {"front", "back", "right", "left", "bottom", "top"};
constexpr const char* surfaceName[] = {"surface"};

void namePrimitiveSubmeshes(bg2e::draw::Drawable& drawable, std::span<const char* const> names)
{
    const auto count = drawable.submeshesCount();
    if (count != names.size())
    {
        throw std::logic_error("Unexpected scene primitive submesh count");
    }

    for (uint32_t i = 0; i < count; ++i)
    {
        drawable.setSubmeshName(names[i], i);
    }
}

unsigned enabledLightCount(bg2e::scene::Node* root)
{
    if (!root || !root->enabled())
    {
        return 0;
    }
    unsigned count = root->light() ? 1u : 0u;
    for (const auto& child : root->children())
    {
        count += enabledLightCount(child.get());
    }
    return count;
}


}

StageScene::StageScene(bg2e::draw::Engine* engine) : _engine(engine)
{
    if (!_engine)
    {
        throw std::invalid_argument("The composer stage requires a draw Engine");
    }
}

std::shared_ptr<bg2e::scene::Node> StageScene::create(std::shared_ptr<command::Dispatcher> commands)
{
    using namespace bg2e;
    if (_root)
    {
        throw std::logic_error("The composer stage is already initialized");
    }
    if (!commands || commands->history().documentState().generation != 1)
    {
        throw std::invalid_argument("The initial stage requires a generation-one dispatcher");
    }
    _root = std::make_shared<scene::Node>("Composer stage");
    _root->setDrawableCacheContext(_engine->createDrawableCache());

    _model = std::make_shared<scene::Node>("Scene");
    _model->setDrawableCacheContext(_engine->createDrawableCache());
    _model->addComponent(new scene::TransformComponent());
    addDefaultContents(_model);
    _root->addChild(_model);
    _document.root = _model;
    _document.generation = 1;
    _document.commands = std::move(commands);
    _document.synchronizeDirty();

    auto floor = std::make_shared<draw::Drawable>();
    floor->setMesh(geo::createPlane(20, 20));
    floor->setRayTracingEnabled(false); // Editor fixture, excluded from future bake snapshots.
    floor->material().setAlbedo(base::Color(0.4f, 0.4f, 0.4f));
    floor->material().setMetalness(0);
    floor->material().setRoughness(0.8f);
    floor->material().setAlphaCutoff(0);
    addDrawable("Floor", floor, {0, -1.05f, 0});
    _floor = _root->children().back();
    _floor->setEnabled(false); // Composer displays authored scene content, not Model Edit fixtures.

    _camera = std::make_shared<scene::Node>("Editor camera");
    _camera->addComponent(new scene::TransformComponent());
    _camera->addComponent(new scene::OrbitCameraComponent());
    _camera->addComponent(new scene::CameraComponent());
    _camera->camera()->setProjection(new bg2e::math::PerspectiveProjection());
    auto* orbit = _camera->getComponent<scene::OrbitCameraComponent>();
    orbit->setWheelSpeed(0.4f);
    orbit->setRotateButtons(true, false, false);
    orbit->setPanButtons(false, false, true);
    orbit->setZoomButtons(false, true, false);
    _model->addChild(_camera);
    resetCamera();

    auto light = std::make_shared<scene::Node>("Stage light");
    light->addComponent(scene::TransformComponent::makeTranslated(2, 2, 2));
    light->addComponent(new scene::LightComponent());
    light->light()->light().setType(base::Light::TypeOmni);
    light->light()->light().setIntensity(45);
    light->light()->light().setCastShadows(true);
    _root->addChild(light);
    _fillLight = light;
    _fillLight->setEnabled(false);
    _scene = std::make_shared<scene::Scene>();
    _scene->setEditing(true);
    _scene->setSceneRoot(_root);
    _scene->prepareTextFonts();
    refreshEnvironment(true);
    _scene->setMainCamera(_camera->camera());
    prepareTools();
    refreshCamera();
    return _root;
}

void StageScene::addDrawable(const char* name, std::shared_ptr<bg2e::draw::Drawable> drawable,
    const glm::vec3& position)
{
    _drawables.push_back(drawable); // Retain partial loads until Engine-bound cleanup.
    drawable->load(_engine);
    auto node = std::make_shared<bg2e::scene::Node>(name);
    node->addComponent(bg2e::scene::TransformComponent::makeTranslated(position));
    node->addComponent(new bg2e::scene::DrawableComponent(std::move(drawable)));
    _root->addChild(node);
}

std::shared_ptr<bg2e::scene::Node> StageScene::createPrimitive(unsigned kind)
{
    constexpr const char* coneNames[] = {"base", "body"};
    constexpr const char* cylinderNames[] = {"top", "bottom", "body"};
    constexpr uint32_t radialSlices = 32;

    std::shared_ptr<bg2e::geo::MeshPNUUT> mesh;
    std::span<const char* const> submeshNames;
    const char* name = nullptr;
    switch (kind)
    {
    case 0:
        name = "Cube";
        submeshNames = cubeNames;
        mesh.reset(bg2e::geo::createCube(1.0f, 1.0f, 1.0f));
        break;
    case 1:
        name = "Sphere";
        submeshNames = surfaceName;
        mesh.reset(bg2e::geo::createSphere(0.3f, 32, 16));
        break;
    case 2:
        name = "Plane";
        submeshNames = surfaceName;
        mesh.reset(bg2e::geo::createPlane(10.0f, 10.0f));
        break;
    case 3:
        name = "Cone";
        submeshNames = coneNames;
        mesh.reset(bg2e::geo::createCone(0.5f, 1.0f, radialSlices));
        break;
    case 4:
        name = "Cylinder";
        submeshNames = cylinderNames;
        mesh.reset(bg2e::geo::createCylinder(0.5f, 1.0f, radialSlices));
        break;
    case 5:
        name = "Torus";
        submeshNames = surfaceName;
        mesh.reset(bg2e::geo::createTorus(0.4f, 0.15f, 32, 16));
        break;
    default:
        throw std::invalid_argument("Unknown scene primitive");
    }

    auto drawable = std::make_shared<bg2e::draw::Drawable>();
    drawable->setMesh(std::move(mesh));
    namePrimitiveSubmeshes(*drawable, submeshNames);
    _drawables.push_back(drawable); // Retain partial GPU initialization for stage cleanup.
    drawable->load(_engine);

    auto node = std::make_shared<bg2e::scene::Node>(name);
    node->addComponent(new bg2e::scene::TransformComponent());
    node->addComponent(new bg2e::scene::DrawableComponent(std::move(drawable)));
    return node;
}

void StageScene::placeNewNode(bg2e::scene::Node& node, bg2e::scene::Node& parent) const
{
    if (!camera() || !camera()->projection() || node.parent() || !contains(&parent) || !node.transform())
    {
        throw std::invalid_argument("Placement requires a detached node, a current parent and an active camera");
    }

    const auto parentWorld = parent.worldMatrix();
    const auto determinant = glm::determinant(parentWorld);
    if (!std::isfinite(determinant) || determinant == 0.0f)
    {
        throw std::invalid_argument("Cannot insert under a non-invertible parent transform");
    }
    const auto inverseParent = glm::inverse(parentWorld);
    const auto cameraWorld = camera()->ownerNode()->worldMatrix();
    // Camera view space looks down -Z; Node::forwardVector() uses +Z.
    const auto forward = glm::normalize(-glm::vec3(cameraWorld[2]));

    auto local = node.transform()->matrix();
    const auto origin = glm::vec3(local[3]);
    float radius = 0.0f;
    const bg2e::scene::BoundingBox bounds(&node);
    if (bounds.isValid())
    {
        // Bounds belong to the detached branch. Enclose them about its origin,
        // then account for all inherited rotation, scale and shear.
        const auto extent = glm::max(glm::abs(bounds.min() - origin), glm::abs(bounds.max() - origin));
        const auto inheritedExtent = glm::abs(glm::vec3(parentWorld[0])) * extent.x +
            glm::abs(glm::vec3(parentWorld[1])) * extent.y + glm::abs(glm::vec3(parentWorld[2])) * extent.z;
        radius = glm::length(inheritedExtent);
    }

    const auto* projection = camera()->projection();
    const auto viewport = projection->viewport();
    const float aspect = viewport.width > 0 && viewport.height > 0 ? viewport.width / viewport.height : 1.0f;
    const float verticalFov = glm::radians(bg2e::utils::cameraVerticalFieldOfView(camera()));
    const float horizontalFov = 2.0f * std::atan(std::tan(verticalFov * 0.5f) * aspect);
    const float fov = std::min(verticalFov, horizontalFov);
    float distance = std::max(5.0f, radius / std::sin(fov * 0.5f) * 1.2f);
    // Keep the origin inside the clip range even when the object cannot fit.
    const float minimumDistance = std::max(projection->near() * 1.1f, 0.01f);
    const float maximumDistance = projection->far() * 0.9f;
    if (!std::isfinite(distance) || !std::isfinite(maximumDistance) || maximumDistance < minimumDistance)
    {
        throw std::invalid_argument("The active camera has an invalid insertion range");
    }
    distance = std::clamp(distance, minimumDistance, maximumDistance);

    const auto position = glm::vec3(cameraWorld[3]) + forward * distance;
    // Change only local translation: preserve the new node's rotation/scale,
    // including unit and coordinate-system conversions on imported branches.
    local[3] = inverseParent * glm::vec4(position, 1.0f);
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
        {
            if (!std::isfinite(local[column][row]))
            {
                throw std::invalid_argument("Insertion produced a non-finite local transform");
            }
        }
    }
    node.transform()->setMatrix(local);
}

void StageScene::resetCamera()
{
    if (_camera)
    {
        auto* orbit = orbitCamera();
        if (!orbit)
        {
            return;
        }
        orbit->setCenter({0, 0, 0});
        orbit->setDistance(8);
        orbit->setRotation({15.0f, 30.0f});
    }
}

bg2e::scene::OrbitCameraComponent* StageScene::orbitCamera() const
{
    for (auto node = _camera.get(); node && contains(node); node = node->parent())
    {
        if (auto* orbit = node->getComponent<bg2e::scene::OrbitCameraComponent>())
        {
            return orbit;
        }
    }
    return nullptr;
}

bool StageScene::frameNode(bg2e::scene::Node* node)
{
    if (!node || !camera() || !orbitCamera())
    {
        return false;
    }
    const bg2e::scene::BoundingBox bounds(node);
    return bounds.isValid() && frameBounds(bounds.center(), bounds.halfSize());
}

bool StageScene::frameBounds(const glm::vec3& center, const glm::vec3& halfSize)
{
    if (!camera() || !camera()->projection() || !orbitCamera())
    {
        return false;
    }
    const float radius = std::max(glm::length(halfSize), 0.01f);
    const auto viewport = camera()->projection()->viewport();
    const float aspect = viewport.width > 0 && viewport.height > 0 ?
        float(viewport.width) / float(viewport.height) : 1.0f;
    const float verticalFov = glm::radians(bg2e::utils::cameraVerticalFieldOfView(camera()));
    const float horizontalFov = 2.0f * std::atan(std::tan(verticalFov * 0.5f) * std::max(aspect, 0.001f));
    const float fov = std::min(verticalFov, horizontalFov);
    const float distance = radius / std::sin(fov * 0.5f) * 1.2f;
    if (!std::isfinite(distance) || distance <= 0.0f)
    {
        return false;
    }
    bg2e::utils::CameraCandidate candidate;
    candidate.target = center;
    candidate.distance = distance;
    auto direction = _camera->worldPosition() - candidate.target;
    if (glm::dot(direction, direction) <= 1e-12f)
    {
        direction = glm::vec3(glm::inverse(camera()->viewMatrix())[2]);
    }
    candidate.position = candidate.target + glm::normalize(direction) * distance;
    applyViewpoint(candidate);
    return true;
}

std::vector<bg2e::utils::ViewSample> StageScene::analyzeBestView(bg2e::scene::Node* node)
{
    if (!node)
    {
        return {};
    }
    if (!_viewpointAnalyzer)
    {
        _viewpointAnalyzer = std::make_unique<bg2e::utils::ViewpointAnalyzer>(_engine);
    }
    auto config = _viewpointAnalyzer->config();
    const float fov = bg2e::utils::cameraVerticalFieldOfView(camera());
    const auto viewport = camera()->projection()->viewport();
    const float aspect = viewport.width > 0 && viewport.height > 0 ?
        float(viewport.width) / float(viewport.height) : 1.0f;
    if (aspect >= 1.0f)
    {
        config.width = 48;
        config.height = std::max(24u, static_cast<uint32_t>(std::lround(48.0f / aspect)));
    }
    else
    {
        config.width = std::max(24u, static_cast<uint32_t>(std::lround(48.0f * aspect)));
        config.height = 48;
    }
    config.targetHeight = {0.5f, 0.5f, 1, false};
    config.distanceScale = {1.15f, 1.15f, 1, false};
    config.fieldOfView = {fov, fov, 1, false};
    _viewpointAnalyzer->setConfig(config);
    return _viewpointAnalyzer->analyze(node);
}

void StageScene::applyViewpoint(const bg2e::utils::CameraCandidate& candidate)
{
    auto orbit = orbitCamera();
    if (!orbit || !orbit->ownerNode())
    {
        throw std::invalid_argument("Viewpoint actions require an authored orbit controller");
    }
    auto local = candidate;
    auto parent = orbit->ownerNode()->parent();
    const auto matrix = parent ? parent->worldMatrix() : glm::mat4(1);
    const glm::vec3 x(matrix[0]), y(matrix[1]), z(matrix[2]);
    const float scale = glm::length(x);
    // An orbit cannot represent shear, reflection or nonuniform parent scale.
    // Reject these without touching the authored pose.
    if (!std::isfinite(scale) || scale < 1e-6f || glm::determinant(glm::mat3(matrix)) <= 0 ||
        std::abs(glm::length(y) - scale) > scale * 1e-4f ||
        std::abs(glm::length(z) - scale) > scale * 1e-4f ||
        std::abs(glm::dot(x, y)) > scale * scale * 1e-4f ||
        std::abs(glm::dot(x, z)) > scale * scale * 1e-4f ||
        std::abs(glm::dot(y, z)) > scale * scale * 1e-4f)
    {
        throw std::invalid_argument("Viewpoint actions require a rigid or uniformly scaled camera parent");
    }
    const auto inverse = glm::inverse(matrix);
    local.target = glm::vec3(inverse * glm::vec4(candidate.target, 1));
    local.position = glm::vec3(inverse * glm::vec4(candidate.position, 1));
    const auto delta = local.position - local.target;
    local.distance = glm::length(delta);
    if (!std::isfinite(local.distance) || local.distance < 1e-6f)
    {
        throw std::invalid_argument("Invalid viewpoint distance");
    }
    local.pitch = glm::degrees(std::asin(std::clamp(delta.y / local.distance, -1.0f, 1.0f)));
    local.yaw = glm::degrees(std::atan2(delta.x, delta.z));
    bg2e::utils::applyViewpointToOrbitCamera(local, orbit, camera());
}

const std::vector<bg2e::utils::AnalyzedSubmesh>& StageScene::analyzedSubmeshes() const
{
    static const std::vector<bg2e::utils::AnalyzedSubmesh> empty;
    return _viewpointAnalyzer ? _viewpointAnalyzer->analyzedSubmeshes() : empty;
}

namespace {
void cleanupTree(bg2e::scene::Node& node)
{
    std::exception_ptr error;
    auto release = [&](const auto& operation)
    {
        try
        {
            operation();
        }
        catch (...)
        {
            if (!error)
            {
                error = std::current_exception();
            }
        }
    };
    if (auto gizmo = node.getComponent<bg2e::manipulation::GizmoComponent>())
    {
        release([&]
        {
            gizmo->cleanupDrawResources();
        });
    }
    if (auto* primitive = node.getComponent<bg2e::scene::PrimitiveDrawableComponent>())
    {
        release([&]
        {
            primitive->releaseResources();
        });
    }
    if (auto* panel = node.getComponent<bg2e::scene::UserInterfaceComponent>())
    {
        panel->releaseResources();
    }
    if (auto* text = node.getComponent<bg2e::scene::TextComponent>())
    {
        text->releaseResources();
    }
    if (auto* instance = node.drawableInstance())
    {
        const auto released = instance->releaseResources();
        if (!released.ok())
        {
            throw std::runtime_error(released.message);
        }
    }
    if (auto component = node.drawable())
    {
        if (auto drawable = component->drawable())
        {
            release([&]
            {
                if (!drawable->cacheUsage().registered)
                {
                    drawable->cleanup();
                }
            });
        }
    }
    for (const auto& child : node.children())
    {
        release([&]
        {
            cleanupTree(*child);
        });
    }
    if (error)
    {
        std::rethrow_exception(error);
    }
}
}

void StageScene::cleanupRetainedNode(const std::shared_ptr<bg2e::scene::Node>& node)
{
    if (node && !node->parent() && !node->scene())
    {
        cleanupTree(*node);
    }
}


void StageScene::discardCandidate(const std::shared_ptr<bg2e::scene::Node>& candidate) noexcept
{
    if (!candidate || candidate->parent() || candidate->scene())
    {
        return;
    }
    try
    {
        cleanupTree(*candidate);
    }
    catch (...)
    {
        // Preserve the original load/adoption exception; detached RAII resources
        // are still released when the last candidate reference is destroyed.
    }
}

namespace {

void addSun(const std::shared_ptr<bg2e::scene::Node>& root, float tilt)
{
    using namespace bg2e;
    auto environment = std::make_shared<scene::Node>("Env and Light");
    auto transform = std::make_shared<scene::TransformComponent>();
    transform->setTranslation(0, 5, 0);
    // LightComponent emits along local +Z. Yaw first, then tilt downward.
    transform->rotate(glm::radians(45.0f), 0, 1, 0);
    transform->rotate(glm::radians(tilt), 1, 0, 0);
    environment->addComponent(transform);
    environment->addComponent(new scene::EnvironmentComponent());
    environment->addComponent(new scene::LightComponent());
    environment->light()->light().setType(base::Light::TypeSun);
    environment->light()->light().setCastShadows(true);
    root->addChild(environment);
}

std::shared_ptr<bg2e::scene::Node> cameraRoot()
{
    using namespace bg2e;
    auto root = std::make_shared<scene::Node>("Scene");
    root->addComponent(new scene::TransformComponent());
    auto camera = std::make_shared<scene::Node>("Camera");
    camera->addComponent(new scene::TransformComponent());
    camera->addComponent(new scene::CameraComponent());
    camera->camera()->setProjection(new bg2e::math::PerspectiveProjection());
    auto orbit = std::make_shared<scene::OrbitCameraComponent>();
    orbit->setDistance(8);
    orbit->setRotation({15, 30});
    orbit->setWheelSpeed(0.4f);
    camera->addComponent(orbit);
    root->addChild(camera);
    return root;
}

}

std::shared_ptr<bg2e::scene::Node> StageScene::projectSceneRoot()
{
    auto root = cameraRoot();
    addSun(root, 45.0f);
    return root;
}

void StageScene::addDefaultContents(const std::shared_ptr<bg2e::scene::Node>& root)
{
    using namespace bg2e;
    const auto fontDirectory = base::PlatformTools::assetPath() / "fonts/didact-gothic";
    auto fonts = std::make_shared<scene::TextFontComponent>();
    fonts->setDeclarations({{"default", fontDirectory / "DidactGothic-Regular.ttf", 0,
        {fontDirectory / "OFL.txt", fontDirectory / "README.md"}}});
    root->addComponent(fonts);

    addSun(root, 60.0f);

    const auto addMesh = [&](const char* name, std::shared_ptr<draw::Drawable> drawable,
        const glm::vec3& position)
    {
        // Keep partially initialized GPU resources in the existing cleanup path.
        _drawables.push_back(drawable);
        auto node = std::make_shared<scene::Node>(name);
        node->addComponent(scene::TransformComponent::makeTranslated(position));
        node->addComponent(new scene::DrawableComponent(drawable));
        root->addChild(node);
        drawable->load(_engine);
    };

    auto floor = std::make_shared<draw::Drawable>();
    floor->setMesh(geo::createPlane(20, 20));
    namePrimitiveSubmeshes(*floor, surfaceName);
    floor->material().setAlbedo(base::Color(0.4f, 0.4f, 0.4f));
    floor->material().setMetalness(0);
    floor->material().setRoughness(0.8f);
    floor->material().setAlphaCutoff(0);
    addMesh("Floor", floor, {0, 0, 0});

    auto cube = std::make_shared<draw::Drawable>();
    cube->setMesh(geo::createCube(1, 1, 1));
    namePrimitiveSubmeshes(*cube, cubeNames);
    cube->iterateMaterials([](auto& material)
    {
        material.setAlbedo(base::Color(0.25f, 0.55f, 0.8f));
        material.setMetalness(0);
        material.setRoughness(0.45f);
        material.setAlphaCutoff(0);
    });
    // Half the side plus the requested 0.1 gap above the floor at Y=0.
    addMesh("Startup model", cube, {0, 0.6f, 0});
}


std::shared_ptr<bg2e::scene::Node> StageScene::newDocumentRoot()
{
    auto root = emptyDocumentRoot();
    try
    {
        addDefaultContents(root);
    }
    catch (...)
    {
        discardCandidate(root);
        throw;
    }
    return root;
}


std::shared_ptr<bg2e::scene::Node> StageScene::emptyDocumentRoot() const
{
    auto root = cameraRoot();
    root->setDrawableCacheContext(_engine->createDrawableCache());
    return root;
}

void StageScene::prepareCameras(const std::shared_ptr<bg2e::scene::Node>& root, bool allowFallback) const
{
    using namespace bg2e;
    if (auto* camera = root->camera())
    {
        auto* projection = camera->projection();
        if (!projection)
        {
            if (!allowFallback)
            {
                throw std::invalid_argument("An authored camera must retain a valid projection");
            }
            auto fallback = std::make_shared<math::OpticalProjection>();
            fallback->setFrameSize(50);
            fallback->setFocalLength(55);
            fallback->setFar(1000);
            camera->setProjection(fallback);
        }
        const auto* prepared = camera->projection();
        if (!std::isfinite(prepared->near()) || !std::isfinite(prepared->far()) ||
            prepared->near() <= 0 || prepared->far() <= prepared->near())
        {
            throw std::invalid_argument("Camera requires finite clipping planes with 0 < near < far");
        }
        float fov = utils::cameraVerticalFieldOfView(camera);
        if (auto perspective = camera->projection<math::PerspectiveProjection>())
        {
            fov = perspective->fov();
        }
        else if (auto optical = camera->projection<math::OpticalProjection>())
        {
            if (!std::isfinite(optical->frameSize()) || !std::isfinite(optical->focalLength()) ||
                optical->frameSize() <= 0 || optical->focalLength() <= 0)
            {
                throw std::invalid_argument("Optical camera requires finite positive film size and focal length");
            }
            fov = glm::degrees(2.0f * std::atan(optical->frameSize() / (2.0f * optical->focalLength())));
        }
        if (!std::isfinite(fov) || fov <= 0 || fov >= 179)
        {
            throw std::invalid_argument("Camera requires a finite vertical field of view in (0, 179)");
        }
    }
    for (const auto& child : root->children())
    {
        prepareCameras(child, allowFallback);
    }
}

std::shared_ptr<bg2e::scene::Node> StageScene::prepareScene(const std::filesystem::path& path,
    bool requireCamera, bg2e::scene::SceneProgressCallback progress,
    std::shared_ptr<bg2e::json::JsonNode> schema, bool realizeResources,
    std::shared_ptr<bg2e::draw::DrawableCache> cache)
{
    // CPU schema parsing may already have completed on the import worker.
    const bool reportParsing = !schema && bool(progress);
    if (!schema)
    {
        schema = bg2e::db::readSceneDocument(path);
    }
    auto nodes = bg2e::json::ObjectReader(schema).getArray("scene");
    if (!nodes)
    {
        throw std::invalid_argument("Scene representation requires a scene array");
    }
    bg2e::scene::SceneLoadProgress parsing;
    parsing.callback = progress;
    if (!requireCamera)
    {
        return bg2e::db::detail::importLegacyPrefab(*nodes, path.parent_path(),
            bg2e::db::LibraryResolver::forDocument(path), realizeResources ? cache : nullptr, &parsing, false);
    }
    parsing.total = bg2e::db::detail::checkEditableNodes(*nodes);
    auto loaded = bg2e::scene::Scene::deserialize(schema, path.parent_path(),
        bg2e::db::LibraryResolver::forDocument(path), reportParsing ? &parsing : nullptr);
    if (!loaded || !loaded->rootNode())
    {
        throw std::invalid_argument("The file does not contain a scene");
    }
    if (requireCamera)
    {
        _loadedCamera = loaded->mainCamera()->ownerNode()->shared_from_this();
        _loadedPlayerSelected = loaded->hasPlayerSelection();
        _loadedPlayer.reset();
        if (auto* player = loaded->mainPlayer())
        {
            _loadedPlayer = player->ownerNode()->shared_from_this();
        }
    }
    auto wrapper = loaded->releaseSceneRoot();
    std::shared_ptr<bg2e::scene::Node> candidate = wrapper;
    if (wrapper->children().size() == 1)
    {
        candidate = wrapper->children().front();
        wrapper->removeChild(candidate); // Unwrap the synthetic level exactly once.
    }
    if (requireCamera)
    {
        bg2e::scene::FindCameraVisitor cameras;
        cameras.setIgnoreDisabled(true);
        cameras.findCameras(candidate.get());
        if (cameras.cameras().empty())
        {
            throw std::invalid_argument("A Composer scene requires an enabled camera; use Import for a prefab");
        }
    }
    prepareCameras(candidate);
    if (requireCamera && enabledLightCount(candidate.get()) > 8)
    {
        throw std::invalid_argument("Draw scenes support at most eight enabled lights");
    }
    candidate->setDrawableCacheContext(cache ? std::move(cache) : _engine->createDrawableCache());
    if (!realizeResources)
    {
        return candidate;
    }
    bg2e::scene::SceneLoadProgress resources;
    resources.callback = std::move(progress);
    try
    {
        loaded->setSceneRoot(candidate);
        candidate->loadResources(*_engine, &resources);
        loaded->releaseSceneRoot();
        return candidate;
    }
    catch (...)
    {
        loaded->releaseSceneRoot();
        discardCandidate(candidate);
        throw;
    }
}

std::shared_ptr<bg2e::scene::Node> StageScene::load(const std::filesystem::path& input,
    std::shared_ptr<bg2e::json::JsonNode> schema, bool realizeResources)
{
    auto path = std::filesystem::absolute(input).lexically_normal();
    if (std::filesystem::is_directory(path))
    {
        path = bg2e::db::resolveSceneLoadPath(path);
    }
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c)
    {
        return static_cast<char>(std::tolower(c));
    });
    if (extension == ".json" || extension == ".bg2scene" || extension == ".bg2e" || extension == ".vitscnj")
    {
        return prepareScene(path, true, nullptr, std::move(schema), realizeResources, _engine->createDrawableCache());
    }
    auto root = emptyDocumentRoot();
    root->addChild(prepareImportWithCache(path, 1.0f, false, nullptr, nullptr, {}, nullptr, nullptr,
        root->drawableCacheContext()));
    return root;
}

std::shared_ptr<bg2e::scene::Node> StageScene::prepareImport(const std::filesystem::path& input,
    float unitsScale, bool sourceIsZUp, bg2e::scene::SceneProgressCallback progress,
    const bg2e::db::GltfDocument* gltf, std::shared_ptr<bg2e::json::JsonNode> schema,
    const bg2e::db::Bg2Mesh* bg2, const bg2e::db::ObjMesh* obj, const ImportRequest* request)
{
    auto cache = _document.root ? _document.root->drawableCacheContext() : nullptr;
    if (!cache)
    {
        cache = _engine->createDrawableCache();
    }
    return prepareImportWithCache(input, unitsScale, sourceIsZUp, std::move(progress), gltf,
        std::move(schema), bg2, obj, std::move(cache), request);
}


std::shared_ptr<bg2e::scene::Node> StageScene::prepareImportWithCache(const std::filesystem::path& input,
    float unitsScale, bool sourceIsZUp, bg2e::scene::SceneProgressCallback progress,
    const bg2e::db::GltfDocument* gltf, std::shared_ptr<bg2e::json::JsonNode> schema,
    const bg2e::db::Bg2Mesh* bg2, const bg2e::db::ObjMesh* obj, std::shared_ptr<bg2e::draw::DrawableCache> cache,
    const ImportRequest* request)
{
    using namespace bg2e;
    if (!std::isfinite(unitsScale) || unitsScale <= 0)
    {
        throw std::invalid_argument("Import units scale must be finite and positive");
    }
    auto path = std::filesystem::absolute(input).lexically_normal();
    if (std::filesystem::is_directory(path))
    {
        path = bg2e::db::resolveSceneLoadPath(path);
    }
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c)
    {
        return static_cast<char>(std::tolower(c));
    });
    std::shared_ptr<scene::Node> node;
    if (request && request->catalog && extension == ".json")
    {
        const db::LibraryResolver catalog(request->catalog, path);
        if (catalog.prefabFile(request->modelId) != path)
        {
            throw std::invalid_argument("Library prefab changed during import");
        }
        node = db::LibraryPrefab::instantiate(catalog, request->modelId, cache, progress, std::move(schema));
    }
    else if (request && request->catalog)
    {
        if (!bg2 || extension != ".bg2")
        {
            throw std::invalid_argument("Library placement requires a parsed BG2 model");
        }
        node = db::instantiateLibraryBg2(db::LibraryResolver(request->catalog), request->modelId,
            path, *bg2, *cache, progress);
    }
    else if (extension == ".bg2" || extension == ".vwglb")
    {
        node = bg2 ? db::loadSceneBg2(path, *bg2, *_engine, progress) : db::loadSceneBg2(path, *_engine, progress);
    }
    else if (extension == ".gltf" || extension == ".glb")
    {
        node = gltf ? db::loadGltf(*gltf, *_engine, progress) : db::loadGltf(path, *_engine, progress);
    }
    else if (extension == ".obj")
    {
        node = std::make_shared<scene::Node>(path.stem().string());
        auto component = std::make_shared<scene::DrawableComponent>(obj ?
            db::loadDrawableObj(*obj, *_engine) : db::loadDrawableObj(path, *_engine));
        component->setResourcePath(path);
        node->addComponent(component);
    }
    else if (extension == ".json" || extension == ".bg2scene" || extension == ".bg2e" || extension == ".vitscnj")
    {
        node = prepareScene(path, false, progress, std::move(schema), true, cache);
    }
    else
    {
        throw std::invalid_argument("Supported imports: BG2, VWGLB, OBJ/MTL, glTF/GLB and scene prefab");
    }
    if (!node)
    {
        throw std::runtime_error("Import returned no scene content");
    }
    auto wrapper = std::make_shared<scene::Node>(path.stem().string());
    wrapper->setDrawableCacheContext(std::move(cache));
    try
    {
        prepareCameras(node);
        auto matrix = glm::mat4(1);
        if (sourceIsZUp)
        {
            matrix = glm::rotate(matrix, glm::radians(-90.0f), glm::vec3(1, 0, 0));
        }
        matrix = glm::scale(matrix, glm::vec3(unitsScale));
        wrapper->addComponent(new scene::TransformComponent(matrix));
        wrapper->addChild(node);
        prepareTools(wrapper);
        return wrapper;
    }
    catch (...)
    {
        if (!node->parent())
        {
            discardCandidate(node);
        }
        discardCandidate(wrapper);
        throw;
    }
}

void StageScene::validateEditingGraph(bool prepareCameraState)
{
    if (enabledLightCount(_document.root.get()) > 8)
    {
        throw std::invalid_argument("Draw scenes support at most eight enabled lights");
    }
    bg2e::scene::FindCameraVisitor cameras;
    cameras.setIgnoreDisabled(true);
    cameras.findCameras(_document.root.get());
    if (cameras.cameras().empty())
    {
        throw std::invalid_argument("Keep at least one enabled document camera");
    }
    prepareCameras(_document.root, prepareCameraState);
}

void StageScene::refreshCamera(bool preserveControllers)
{
    refreshEnvironment();
    if (_fillLight && enabledLightCount(_document.root.get()) >= 8)
    {
        _fillLight->setEnabled(false);
    }
    auto* camera = _scene->mainCamera();
    if (!contains(camera->ownerNode()))
    {
        throw std::logic_error("The active camera must belong to the editable scene");
    }
    auto next = camera->ownerNode()->shared_from_this();
    if (_camera != next && !preserveControllers)
    {
        // Controller clones retain authored settings and clear transient
        // pressed-button state before another camera starts receiving input.
        auto resetControllers = [&](bg2e::scene::Node* node)
        {
            for (; node && contains(node); node = node->parent())
            {
                if (auto controller = node->getComponent<bg2e::scene::OrbitCameraComponent>())
                {
                    auto fresh = bg2e::scene::editing::cloneComponent(*controller);
                    node->removeComponent(controller->shared_from_this());
                    node->addComponent(fresh);
                }
            }
        };
        resetControllers(_camera.get());
        resetControllers(next.get());
    }
    _camera = std::move(next);
    _scene->updateLights();
    _scene->updateEnvironment();
}

StageScene::EditingState StageScene::editingState() const
{
    EditingState state;
    state.camera = _camera;
    state.explicitPlayer = _scene->hasPlayerSelection();
    if (state.explicitPlayer)
    {
        if (auto* player = _scene->mainPlayer())
        {
            state.player = player->ownerNode()->shared_from_this();
        }
    }
    state.explicitEnvironment = _scene->hasExplicitMainEnvironment();
    if (state.explicitEnvironment)
    {
        if (auto environment = _scene->mainEnvironment())
        {
            state.environment = std::dynamic_pointer_cast<bg2e::scene::EnvironmentComponent>(environment->shared_from_this());
        }
    }
    state.fillEnabled = _fillLight && _fillLight->enabled();
    state.knownEnvironments = _knownEnvironmentNodes;
    return state;
}


void StageScene::restoreEditingState(const EditingState& state)
{
    auto camera = state.camera.lock();
    auto environment = state.environment.lock();
    auto player = state.player.lock();
    if (player && (!contains(player.get()) || !player->getComponent<bg2e::scene::PlayerControllerComponent>()))
    {
        throw std::logic_error("Cannot restore stale main player");
    }
    if (!camera || !contains(camera.get()) || !camera->camera() ||
        (environment && !contains(environment->ownerNode())))
    {
        throw std::logic_error("Cannot restore stale scene references");
    }
    // Copy before changing any active reference; allocation can fail safely.
    auto known = state.knownEnvironments;
    _scene->setMainCamera(camera->camera());
    if (state.explicitPlayer)
    {
        _scene->setMainPlayer(player ? player->getComponent<bg2e::scene::PlayerControllerComponent>() : nullptr);
    }
    else
    {
        _scene->resetMainPlayerSelection();
    }
    if (state.explicitEnvironment)
    {
        _scene->setMainEnvironment(environment.get());
    }
    else
    {
        _scene->resetMainEnvironmentSelection();
    }
    _camera = std::move(camera);
    _knownEnvironmentNodes = std::move(known);
    if (_fillLight)
    {
        _fillLight->setEnabled(state.fillEnabled);
    }
    _scene->updateLights();
    if (state.explicitEnvironment)
    {
        _scene->updateEnvironment();
    }
}


void StageScene::adopt(std::shared_ptr<bg2e::scene::Node> candidate, const std::filesystem::path& source,
    std::shared_ptr<command::Dispatcher> commands, std::function<void(bool restoring)> rebind)
{
    if (!candidate || candidate->parent() || candidate->scene())
    {
        throw std::invalid_argument("Cannot adopt an empty or attached scene");
    }
    bg2e::scene::FindCameraVisitor cameras;
    cameras.setIgnoreDisabled(true);
    cameras.findCameras(candidate.get());
    if (cameras.cameras().empty())
    {
        throw std::invalid_argument("A Composer document requires an enabled camera");
    }
    prepareCameras(candidate);
    const unsigned totalLights = enabledLightCount(candidate.get());
    if (totalLights > 8)
    {
        throw std::invalid_argument("Draw scenes support at most eight enabled lights");
    }
    Document next;
    next.root = candidate;
    next.sourcePath = source.empty() ? source : std::filesystem::absolute(source).lexically_normal();
    if (!source.empty() && std::filesystem::is_directory(next.sourcePath))
    {
        next.sourcePath = bg2e::db::resolveSceneLoadPath(next.sourcePath);
    }
    const auto extension = next.sourcePath.extension().string();
    next.dirty = !source.empty() && extension != ".json" && extension != ".bg2scene" && extension != ".bg2e" && extension != ".vitscnj";
    if (!source.empty() && !next.dirty)
    {
        next.savePath = next.sourcePath;
    }
    next.generation = _document.generation + 1;
    if (!commands || commands->history().documentState().generation != next.generation)
    {
        throw std::invalid_argument("Replacement requires a prepared command dispatcher");
    }
    next.commands = std::move(commands);
    if (next.dirty)
    {
        next.commands->history().noteNonhistoricalChange(bg2e::app::CommandCompatibility::Preserve);
    }
    next.synchronizeDirty();
    // Keep the original document/history and stage order until publication is
    // known to be usable. Failures before this point never touch either.
    auto previousDocument = _document;
    auto previousModel = _model;
    const auto previousChildren = _root->children();
    const auto previousState = editingState();
    _retired.reserve(_retired.size() + 2);
    _root->addChild(candidate);
    try
    {
        if (previousModel)
        {
            _root->removeChild(previousModel);
        }
        _model = candidate;
        _document = std::move(next);
        _scene->prepareTextFonts();
        _scene->resetMainPlayerSelection();
        if (auto selected = _loadedCamera.lock(); selected && contains(selected.get()) && selected->camera())
        {
            _scene->setMainCamera(selected->camera());
            if (_loadedPlayerSelected)
            {
                auto player = _loadedPlayer.lock();
                _scene->setMainPlayer(player ? player->getComponent<bg2e::scene::PlayerControllerComponent>() : nullptr);
            }
        }
        refreshEnvironment(true);
        if (totalLights == 8)
        {
            _fillLight->setEnabled(false);
        }
        refreshCamera(true);
        if (rebind)
        {
            rebind(false);
        }
    }
    catch (...)
    {
        try
        {
            _root->removeChild(candidate);
            for (const auto& child : previousChildren)
            {
                _root->removeChild(child);
            }
            for (const auto& child : previousChildren)
            {
                _root->addChild(child);
            }
            _model = previousModel;
            _document = std::move(previousDocument);
            _scene->prepareTextFonts();
            restoreEditingState(previousState);
            if (rebind)
            {
                rebind(true);
            }
        }
        catch (...)
        {
            // Neither publication can be assumed usable. Preserve both branches
            // until renderer-first teardown, and explicitly block history replay.
            if (previousModel)
            {
                _retired.push_back(previousModel);
            }
            _retired.push_back(candidate);
            if (_document.commands)
            {
                _document.commands->history().reportExternalFault();
                _document.synchronizeDirty();
            }
            throw;
        }
        throw;
    }
    bg2e::scene::detail::ProjectSceneHost::setDocument(*_scene, _document.savePath);
    if (previousModel)
    {
        _retired.push_back(previousModel);
    }
}

bool StageScene::save(const std::filesystem::path& path, bool destinationConfirmed, bool recoverySnapshot)
try
{
    if (!_document.root)
    {
        throw std::logic_error("No document is open");
    }
    std::vector<std::string> warnings;
    if (recoverySnapshot)
    {
        warnings.push_back("An active edit could not be settled; saved the currently recoverable state");
    }
    if (_document.commands && (_document.commands->pending() ||
        _document.commands->history().transactionActive() || _document.commands->history().faulted()))
    {
        warnings.push_back("Document commands are not settled; saved the currently recoverable state");
    }
    _document.synchronizeDirty();
    if (_document.pendingCompatibility != bg2e::app::CommandCompatibility::Unspecified)
    {
        warnings.push_back("Some document changes could not be recorded in undo history");
    }
    const auto target = bg2e::db::inspectSceneSaveTarget(path);
    const bool current = !target.pathChanged && target.path == _document.savePath;
    auto committedPath = bg2e::db::confirmSceneSavePath(path, bg2e::db::SceneSavePathSource::Direct,
        bg2e::db::SceneArtifactType::Scene,
        destinationConfirmed || current ? bg2e::db::SceneOverwritePolicy::Allow : bg2e::db::SceneOverwritePolicy::Confirm);
    if (committedPath.empty())
    {
        return false;
    }
    try
    {
        refreshCamera();
        // Persist the visible camera pose with no pending fly-mode key-up or
        // mouse-smoothing tail that would modify the document after markSaved.
        if (auto* orbit = orbitCamera())
        {
            orbit->cancelInput();
        }
        bg2e::scene::UpdateVisitor update;
        update.update(_document.root.get(), 0);
    }
    catch (const std::exception& error)
    {
        warnings.push_back(std::string("Scene update failed before save: ") + error.what());
    }
    bg2e::db::SceneSaveReport report;
    if (!bg2e::db::detail::saveEditableScene(_document.root.get(), *_engine, committedPath, report))
    {
        throw std::runtime_error(report.error);
    }
    warnings.insert(warnings.end(), report.warnings.begin(), report.warnings.end());
    _document.savePath = std::move(committedPath);
    bg2e::scene::detail::ProjectSceneHost::setDocument(*_scene, _document.savePath);
    _document.incompleteSave = !warnings.empty();
    // A partial snapshot must never authorize closing/replacing the live graph.
    if (_document.incompleteSave)
    {
        _document.synchronizeDirty();
        std::string details;
        for (const auto& warning : warnings)
        {
            details += "\n" + warning;
        }
        bg2e::app::MessageBox::showWarning("Scene saved partially",
            "Recoverable data was saved to:\n" + _document.savePath.string() +
            "\n\nThe scene remains modified and open. Resolve these issues before closing or replacing it." + details);
        return false;
    }
    // Mark history saved only after complete resource/main publication succeeds.
    if (_document.commands)
    {
        const auto saved = _document.commands->history().markSaved();
        if (!saved.accepted())
        {
            _document.incompleteSave = true;
            _document.synchronizeDirty();
            bg2e::app::MessageBox::showWarning("Scene saved; history incomplete",
                "The scene was written, but its undo history could not be marked saved. The scene remains open and modified.");
            return false;
        }
    }
    _document.synchronizeDirty();
    return true;
}
catch (const std::exception& error)
{
    bg2e::app::MessageBox::showError("Scene save failed",
        "Could not save to:\n" + path.string() + "\n\n" + error.what() +
        "\n\nThe document remains open. Try Save As with another location.");
    return false;
}
catch (...)
{
    bg2e::app::MessageBox::showError("Scene save failed",
        "An unknown error prevented saving to:\n" + path.string() +
        "\n\nThe document remains open. Try Save As with another location.");
    return false;
}

bool StageScene::saveVolumeSnapshot(const std::filesystem::path& confirmedPath)
{
    auto previousPath = _document.savePath;
    const bool previouslyIncomplete = _document.incompleteSave;
    if (save(confirmedPath, true))
    {
        return true;
    }
    // A partial publication may have written a recoverable file. Keep that
    // diagnostic and dirty flag, while keeping the confirmed destination.
    _document.savePath.swap(previousPath);
    _document.incompleteSave = _document.incompleteSave || previouslyIncomplete;
    _document.synchronizeDirty();
    return false;
}

bool StageScene::exportModels(const std::vector<std::shared_ptr<bg2e::scene::Node>>& nodes,
    const std::filesystem::path& destination, bool batch)
{
    using namespace bg2e;
    if (destination.empty() || nodes.empty() || (!batch && nodes.size() != 1))
    {
        throw std::invalid_argument("Model export requires an output and explicit selected nodes");
    }
    std::vector<std::pair<std::shared_ptr<scene::Node>, std::filesystem::path>> exports;
    std::set<std::string> names;
    // Validate every target/name before publishing the first file. Batch mode
    // depends on selection count; non-drawable selections are skipped only there.
    for (const auto& node : nodes)
    {
        if (!node || !contains(node.get()))
        {
            throw std::invalid_argument("Model export target is no longer in the document");
        }
        auto component = node->drawable();
        if (node->getComponent<scene::PrimitiveDrawableComponent>())
        {
            std::fprintf(stderr, "Use Drawable > Convert to Drawable before exporting a primitive as BG2.\n");
            return false;
        }
        if ((component && !component->requiresBg2Export()) || node->getComponent<scene::TextComponent>())
        {
            std::fprintf(stderr, "Procedural text is editable scene content, not an exportable BG2 model.\n");
            return false;
        }
        if (!component || !component->drawable())
        {
            if (!batch)
            {
                throw std::invalid_argument("The selected node does not own a draw model");
            }
            continue;
        }
        auto output = destination;
        if (batch)
        {
            const auto& name = node->name();
            if (name.empty() || name == "." || name == ".." || name.back() == '.' || name.back() == ' ' ||
                name.find_first_of("/\\:<>\"|?*") != std::string::npos ||
                std::any_of(name.begin(), name.end(), [](unsigned char c)
                {
                    return c < 32;
                }))
            {
                throw std::invalid_argument("Model name is not a portable export directory: " + name);
            }
            auto key = name;
            std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c)
            {
                return static_cast<char>(std::toupper(c));
            });
            const auto stem = key.substr(0, key.find('.'));
            if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" ||
                (stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && stem[3] >= '1' && stem[3] <= '9') ||
                !names.insert(key).second)
            {
                throw std::invalid_argument("Reserved or duplicate model export name: " + name);
            }
            output /= name;
            if (std::filesystem::exists(output))
            {
                throw std::invalid_argument("Batch export directory already exists: " + output.string());
            }
            output /= name + ".bg2";
        }
        else if (output.extension() != ".bg2")
        {
            throw std::invalid_argument("Export a model with a .bg2 extension");
        }
        // Snapshot the existing owner directly; a transient second owner would
        // violate exclusive resource identity and invalidate instance semantics.
        exports.emplace_back(node, std::move(output));
    }
    for (const auto& [model, output] : exports)
    {
        // Each complete writer is transactional. A later batch failure leaves
        // earlier exported models intact and reports the failed destination.
        if (!db::exportDrawableModelBg2(output, *_engine, model.get()))
        {
            return false;
        }
    }
    return true;
}

std::shared_ptr<command::SceneRetention> StageScene::retainForCommand(const std::shared_ptr<bg2e::scene::Node>& node)
{
    for (const auto& lease : _commandRetained)
    {
        if (lease->node == node)
        {
            return lease;
        }
    }
    if (!node->drawableCacheContext())
    {
        node->setDrawableCacheContext(_document.root ? _document.root->drawableCacheContext() : _engine->createDrawableCache());
    }
    bg2e::scene::DrawableComponent::prepareResources(node.get(), *_engine);
    auto lease = std::make_shared<command::SceneRetention>(node);
    _commandRetained.push_back(lease);
    return lease;
}


std::shared_ptr<command::SceneRetention> StageScene::retainForCommand(const std::shared_ptr<bg2e::scene::Component>& component)
{
    for (const auto& lease : _commandRetained)
    {
        if (lease->component == component)
        {
            return lease;
        }
    }
    auto lease = std::make_shared<command::SceneRetention>(component);
    _commandRetained.push_back(lease);
    return lease;
}


std::shared_ptr<command::SceneRetention> StageScene::retainPreparedEnvironment(const std::shared_ptr<bg2e::scene::Node>& node)
{
    auto lease = std::make_shared<command::SceneRetention>(node, true);
    _commandRetained.push_back(lease);
    return lease;
}


void StageScene::releaseRetired()
{
    std::exception_ptr error;
    const auto heldByHistory = [&](bg2e::scene::Node* root)
    {
        for (const auto& lease : _commandRetained)
        {
            if (lease.use_count() <= 1)
            {
                continue;
            }
            auto* node = lease->node ? lease->node.get() : lease->component->ownerNode();
            for (; node; node = node->parent())
            {
                if (node == root)
                {
                    return true;
                }
            }
        }
        return false;
    };
    for (auto it = _commandRetained.begin(); it != _commandRetained.end();)
    {
        if (it->use_count() != 1)
        {
            ++it;
            continue;
        }
        if ((*it)->node && heldByHistory((*it)->node.get()))
        {
            ++it;
            continue;
        }
        if ((*it)->detached())
        {
            _engine->device()->waitIdle();
            (*it)->release(*this);
        }
        it = _commandRetained.erase(it);
    }
    for (auto it = _retired.begin(); it != _retired.end();)
    {
        if (heldByHistory(it->get()))
        {
            ++it;
            continue;
        }
        try
        {
            _engine->device()->waitIdle();
            cleanupTree(**it);
            it = _retired.erase(it);
        }
        catch (...)
        {
            if (!error)
            {
                error = std::current_exception();
            }
            ++it;
        }
    }
    // Primitive construction retains partial resources until a stopped cleanup.
    // Once a resource is registered, its cache owns residency. Drop construction
    // references so displaced versions live only as long as explicit users.
    std::erase_if(_drawables, [](const auto& drawable)
    {
        return drawable->cacheUsage().registered || (!drawable->isLoaded() && !drawable->engine());
    });
    if (error)
    {
        std::rethrow_exception(error);
    }
}

namespace {
void visitNodes(const std::shared_ptr<bg2e::scene::Node>& node,
    const std::function<void(const std::shared_ptr<bg2e::scene::Node>&)>& callback)
{
    callback(node);
    for (const auto& child : node->children())
    {
        visitNodes(child, callback);
    }
}
}

bool StageScene::contains(bg2e::scene::Node* node) const
{
    for (auto current = node; current; current = current->parent())
    {
        if (current == _document.root.get())
        {
            return true;
        }
    }
    return false;
}

void StageScene::prepareTools(std::shared_ptr<bg2e::scene::Node> root)
{
    // The initial environment light is a stage fixture, outside the document
    // subtree. Refresh its tools alongside document tools after loads/edits too.
    const bool refresh = !root;
    if (refresh && _fillLight)
    {
        prepareTools(_fillLight);
    }
    if (!root)
    {
        root = _document.root;
    }
    if (!root)
    {
        return;
    }
    if (!root->drawableCacheContext())
    {
        root->setDrawableCacheContext(_document.root ? _document.root->drawableCacheContext() : _engine->createDrawableCache());
    }
    bg2e::scene::DrawableComponent::prepareResources(root.get(), *_engine);
    bg2e::scene::DrawableInstanceComponent::prepareResources(root.get(), *_engine);
    bg2e::scene::PrimitiveDrawableComponent::prepareResources(root.get(), *_engine);
    std::set<bg2e::draw::Drawable*> drawables;
    std::set<bg2e::geo::Mesh*> meshes;
    visitNodes(root, [&](const auto& node)
    {
        using namespace bg2e;
        if (auto component = node->drawable())
        {
            if (auto drawable = component->drawable())
            {
                if (drawables.contains(drawable.get()) || meshes.contains(drawable->mesh().get()))
                {
                    drawable = drawable->clone();
                    const auto assigned = component->setDrawable(drawable);
                    if (!assigned.ok())
                    {
                        throw std::runtime_error(assigned.message);
                    }
                }
                drawables.insert(drawable.get());
                meshes.insert(drawable->mesh().get());
            }
        }
        if (!node->template getComponent<manipulation::SelectableComponent>())
        {
            auto selectable = std::make_shared<manipulation::SelectableComponent>();
            selectable->setIgnoreSerialization(true);
            node->addComponent(selectable);
        }
        node->template getComponent<manipulation::SelectableComponent>()->update(0);
        if (!node->template getComponent<manipulation::GizmoComponent>())
        {
            node->addComponent(new manipulation::GizmoComponent(_engine));
        }
        node->template getComponent<manipulation::GizmoComponent>()->synchronizeResources();
    });
    if (refresh)
    {
        refreshCamera(true);
    }
}

void StageScene::prepareCommandCandidate(const std::shared_ptr<bg2e::scene::Node>& node)
{
    command::requireSupportedTree(node);
    prepareCameras(node);
    prepareTools(node);
}


float StageScene::floorHeight() const
{
    return _floor ? _floor->transform()->translation().y : 0;
}

std::shared_ptr<bg2e::scene::Node> StageScene::environmentNode() const
{
    auto* environment = _scene ? _scene->mainEnvironment() : nullptr;
    return environment ? environment->ownerNode()->shared_from_this() : nullptr;
}

void StageScene::refreshEnvironment(bool reset)
{
    if (!_scene)
    {
        return;
    }
    if (reset)
    {
        _scene->resetMainEnvironmentSelection();
    }
    std::vector<std::shared_ptr<bg2e::scene::Node>> eligible;
    std::function<void(const std::shared_ptr<bg2e::scene::Node>&)> collect;
    collect = [&](const auto& node)
    {
        if (!node || !node->enabled())
        {
            return;
        }
        if (node->environment())
        {
            eligible.push_back(node);
        }
        for (const auto& child : node->children())
        {
            collect(child);
        }
    };
    collect(_document.root);
    const bool hadSelection = _scene->hasExplicitMainEnvironment();
    auto* active = hadSelection ? _scene->mainEnvironment() : nullptr;
    std::map<std::string, std::weak_ptr<bg2e::scene::EnvironmentComponent>> known;
    for (const auto& node : eligible)
    {
        auto environment = std::dynamic_pointer_cast<bg2e::scene::EnvironmentComponent>(node->environment()->shared_from_this());
        known.emplace(node->identifier(), environment);
        const auto previous = _knownEnvironmentNodes.find(node->identifier());
        const bool added = previous == _knownEnvironmentNodes.end() || previous->second.lock() != environment;
        if (!active && (reset || added))
        {
            active = node->environment();
        }
    }
    if (active || reset || hadSelection)
    {
        _scene->setMainEnvironment(active);
    }
    _knownEnvironmentNodes = std::move(known);
}

void StageScene::environmentComponentReplaced(bg2e::scene::Node& node)
{
    const auto known = _knownEnvironmentNodes.find(node.identifier());
    if (known != _knownEnvironmentNodes.end())
    {
        auto* environment = node.environment();
        known->second = environment ?
            std::dynamic_pointer_cast<bg2e::scene::EnvironmentComponent>(environment->shared_from_this()) : nullptr;
    }
}

std::shared_ptr<bg2e::scene::Node> StageScene::environmentPreset() const
{
    auto result = std::make_shared<bg2e::scene::Node>("Draw editor environment");
    auto source = environmentNode();
    if (source)
    {
        result->addComponent(source->environment()->clone());
    }
    else
    {
        result->addComponent(new bg2e::scene::EnvironmentComponent());
    }
    if (_document.root)
    {
        visitNodes(_document.root, [&](const auto& node)
        {
            if (node->light())
            {
                auto light = std::make_shared<bg2e::scene::Node>(node->name());
                light->addComponent(node->light()->clone());
                light->addComponent(new bg2e::scene::TransformComponent(node->worldMatrix()));
                result->addChild(light);
            }
        });
    }
    auto floor = std::make_shared<bg2e::scene::Node>("Stage floor");
    floor->setEnabled(_floor->enabled());
    floor->addComponent(_floor->transform()->clone());
    result->addChild(floor);
    auto fill = std::make_shared<bg2e::scene::Node>("Stage fill light");
    fill->setEnabled(fillLightEnabled());
    fill->addComponent(_fillLight->transform()->clone());
    if (_fillLight->light())
    {
        fill->addComponent(_fillLight->light()->clone());
    }
    result->addChild(fill);
    return result;
}

void StageScene::validateEnvironmentPreset(const std::shared_ptr<bg2e::scene::Node>& preset) const
{
    if (!_document.root || !preset || !preset->environment())
    {
        throw std::invalid_argument("Invalid environment preset root");
    }
    for (const auto& [type, component] : preset->components())
    {
        if (!dynamic_cast<bg2e::scene::EnvironmentComponent*>(component.get()) &&
            !dynamic_cast<bg2e::scene::TransformComponent*>(component.get()))
        {
            throw std::invalid_argument("Unsupported environment preset root component");
        }
    }
    const auto determinant = glm::determinant(_document.root->worldMatrix());
    if (!std::isfinite(determinant) || std::abs(determinant) < 1e-12f)
    {
        throw std::invalid_argument("Cannot restore world-space lighting under a singular document transform");
    }
    unsigned lights = 0;
    for (const auto& child : preset->children())
    {
        if (!child->children().empty() || !child->transform() || (!child->light() && child->name() != "Stage floor" && child->name() != "Stage fill light"))
        {
            throw std::invalid_argument("Environment preset contains an unsupported node");
        }
        for (const auto& [type, component] : child->components())
        {
            if (!dynamic_cast<bg2e::scene::TransformComponent*>(component.get()) &&
                !dynamic_cast<bg2e::scene::LightComponent*>(component.get()))
            {
                throw std::invalid_argument("Unsupported environment preset child component");
            }
        }
        lights += child->name() != "Stage fill light" && bool(child->light());
    }
    if (lights > 5)
    {
        throw std::invalid_argument("An editor environment supports at most five lights");
    }
    const auto source = preset->environment()->environmentImage();
    if (!source.empty())
    {
        std::unique_ptr<bg2e::base::Image> pixels(bg2e::db::loadImage(source));
        if (!pixels)
        {
            throw std::invalid_argument("Could not decode the preset environment image");
        }
    }
}

void StageScene::cleanup()
{
    bg2e::manipulation::GizmoComponent::setCurrentTransform(nullptr);
    _viewpointAnalyzer.reset();
    _camera.reset();
    _floor.reset();
    _fillLight.reset();
    std::exception_ptr error;
    try
    {
        if (_document.root)
        {
            cleanupTree(*_document.root);
        }
    }
    catch (...)
    {
        error = std::current_exception();
    }
    try
    {
        releaseRetired();
    }
    catch (...)
    {
        if (!error)
        {
            error = std::current_exception();
        }
    }
    _document.root.reset();
    _model.reset();
    _scene.reset();
    _knownEnvironmentNodes.clear();
    _root.reset();
    for (auto& drawable : _drawables)
    {
        try
        {
            if (!drawable->cacheUsage().registered)
            {
                drawable->cleanup();
            }
        }
        catch (...)
        {
            if (!error)
            {
                error = std::current_exception();
            }
        }
    }
    _drawables.clear();
    if (error)
    {
        std::rethrow_exception(error);
    }
}

}
