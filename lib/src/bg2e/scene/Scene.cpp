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

#include <bg2e/scene/UIInteractionComponent.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/detail/ProjectSceneHost.hpp>
#include <bg2e/app/MainLoop.hpp>
#include "SceneConfiguration.hpp"
#include <algorithm>
#include <bg2e/db/LibraryResolver.hpp>
#include <bg2e/physics/SimulationDelegate.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/FindNodeVisitor.hpp>
#include <bg2e/scene/FindCameraVisitor.hpp>
#include <bg2e/scene/FindNodeComponentVisitor.hpp>
#include <bg2e/json/JsonParser.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/base/Log.hpp>
#include <bg2e/base/PlatformTools.hpp>
#include <fstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace bg2e::scene {

std::filesystem::path Scene::configuredScene(const char* role)
{
    namespace fs = std::filesystem;
    const auto config = detail::runtimeSceneConfig();
    if (!config.empty())
    {
        std::ifstream input(config, std::ios::binary);
        if (!input)
        {
            throw std::runtime_error("Cannot read " + config.string());
        }
        auto data = json::JsonParser(&input).parse();
        if (!data || !data->isObject())
        {
            throw std::runtime_error("Expected a JSON object in " + config.string());
        }
        const auto field = [&](const char* key) -> std::string
        {
            const auto& fields = data->objectValue();
            const auto it = fields.find(key);
            if (it == fields.end())
            {
                return {};
            }
            if (!it->second || !it->second->isString() || it->second->stringValue().find('\0') != std::string::npos)
            {
                throw std::runtime_error("Invalid " + std::string(key) + " in " + config.string());
            }
            return it->second->stringValue();
        };
        const auto name = field(role);
        if (name.empty())
        {
            return {};
        }
        const auto directory = detail::sceneDirectory(config, field("searchPath"));
        if (directory.empty() || name == "." || name == ".." ||
            name.find_first_of("/\\:") != std::string::npos)
        {
            throw std::runtime_error("Expected a relative searchPath and a scene name in " + config.string());
        }
        const fs::path stem(std::u8string(name.begin(), name.end()));
        const auto folder = (directory / stem).lexically_normal();
        auto document = folder / stem;
        document += ".json";
        if (!fs::is_regular_file(document))
        {
            throw std::runtime_error("Missing configured scene: " + document.string());
        }
        return folder;
    }
    return {};
}

namespace {
Node* findByUuid(Node* node, const std::string& uuid)
{
    if (!node || node->identifier() == uuid)
    {
        return node;
    }
    for (const auto& child : node->children())
    {
        if (auto* match = findByUuid(child.get(), uuid))
        {
            return match;
        }
    }
    return nullptr;
}

bool enabledInScene(Node* node, Node* root)
{
    for (; node && node->enabled(); node = node->parent())
    {
        if (node == root)
        {
            return true;
        }
    }
    return false;
}

PlayerControllerComponent* resolvePlayer(PlayerControllerComponent* player, const Scene* scene)
{
    if (!player)
    {
        return nullptr;
    }
    auto* node = player->ownerNode();
    if (node && node->scene() == scene)
    {
        for (const auto& component : node->orderedComponents())
        {
            if (component.get() == player)
            {
                return node->getComponent<PlayerControllerComponent>();
            }
        }
    }
    throw std::invalid_argument("Player must belong to this scene");
}
}

std::vector<std::string> Scene::projectScenes()
{
    namespace fs = std::filesystem;
    const auto* loop = app::MainLoop::current();
    const auto directory = loop ? loop->sdkScenePath() : fs::path{};
    std::vector<std::string> names;
    if (directory.empty())
    {
        return names;
    }
    std::error_code error;
    for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
    {
        const auto& folder = it->path();
        std::error_code status;
        if (!fs::is_directory(it->symlink_status(status)))
        {
            continue;
        }
        auto document = folder / folder.filename();
        document += ".json";
        if (fs::is_regular_file(fs::symlink_status(document, status)))
        {
            const auto utf8 = folder.filename().u8string();
            std::string name(utf8.begin(), utf8.end());
            if (name.find_first_of("/\\:") == std::string::npos)
            {
                names.push_back(std::move(name));
            }
        }
    }
    if (error)
    {
        bg2e_log_error << "Cannot list project scenes: " << error.message() << bg2e_log_end;
        return {};
    }
    std::ranges::sort(names);
    return names;
}

void detail::ProjectSceneHost::setDocument(Scene& scene, const std::filesystem::path& file)
{
    namespace fs = std::filesystem;
    scene._projectName.clear();
    const auto* loop = app::MainLoop::current();
    if (!loop || file.empty() || file.extension() != ".json" || file.stem() != file.parent_path().filename())
    {
        return;
    }
    const auto directory = loop->sdkScenePath();
    std::error_code ec;
    if (!directory.empty() && fs::equivalent(directory, file.parent_path().parent_path(), ec) &&
        fs::is_directory(fs::symlink_status(file.parent_path(), ec)) && fs::is_regular_file(fs::symlink_status(file, ec)))
    {
        const auto name = file.stem().u8string();
        scene._projectName.assign(name.begin(), name.end());
    }
}

std::string Scene::projectSceneName() const
{
    return _projectName;
}

SceneOpenResult Scene::openProjectScene(const std::string& name)
{
    const auto* loop = app::MainLoop::current();
    if (!loop || (loop->mode() != app::ApplicationMode::SdkPlayer &&
        loop->mode() != app::ApplicationMode::PackagedPlayer))
    {
        return SceneOpenResult::NotSupported;
    }
    if (!_simulation || !_requestScene)
    {
        return SceneOpenResult::NotActive;
    }
    if (name.empty() || name == "." || name == ".." || name.find_first_of("/\\:") != std::string::npos ||
        name.find('\0') != std::string::npos)
    {
        return SceneOpenResult::InvalidName;
    }
    return _requestScene(name);
}

std::filesystem::path Scene::defaultEditScenePath()
{
    return configuredScene("defaultEditScene");
}

std::filesystem::path Scene::defaultSimulationScenePath()
{
    return configuredScene("defaultSimulationScene");
}

Scene::~Scene()
{
    if (_sceneRoot && _sceneRoot->_scene == this)
    {
        _sceneRoot->_scene = nullptr;
    }
}

std::shared_ptr<Scene> Scene::deserialize(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& basePath, SceneLoadProgress* progress)
{
    return deserialize(std::move(jsonData), basePath, db::LibraryResolver::forDocument(basePath), progress);
}

std::shared_ptr<Scene> Scene::deserialize(std::shared_ptr<json::JsonNode> jsonData,
    const std::filesystem::path& basePath, const db::LibraryResolver& resolver, SceneLoadProgress* progress)
{
    json::ObjectReader reader(jsonData);
    if (!reader.isValid() || !reader.getArray("scene"))
    {
        throw std::invalid_argument("Scene representation requires a scene array");
    }

    // Read and log version
    if (auto version = reader.getObject("version"))
    {
        int major = version->getInteger<int>("major").value_or(0);
        int minor = version->getInteger<int>("minor").value_or(0);
        int rev = version->getInteger<int>("rev").value_or(0);
        bg2e_log_debug << "Loading scene file version " << major << "." << minor << "." << rev << bg2e_log_end;
    }

    // Create root node
    auto sceneRoot = std::make_shared<Node>("scene root");

    std::unordered_map<std::string, Node*> references;
    if (auto sceneList = reader.getArray("scene"))
    {
        for (std::size_t i = 0; i < sceneList->size(); ++i)
        {
            auto nodeData = sceneList->getObject(i);
            if (!nodeData)
            {
                throw std::invalid_argument("Invalid scene node representation");
            }
            auto node = std::make_shared<Node>();
            node->deserializeTree(nodeData->node(), basePath, progress, references, resolver);
            sceneRoot->addChild(node);
        }
    }

    auto scene = std::make_shared<Scene>();
    scene->setSceneRoot(sceneRoot);
    const auto referencedNode = [&](const std::string& field) -> Node*
    {
        const auto id = reader.getString(field);
        if (!id || id->empty())
        {
            return nullptr;
        }
        const auto found = references.find(*id);
        return found == references.end() ? nullptr : found->second;
    };
    if (reader.getNode("mainCamera"))
    {
        auto* node = referencedNode("mainCamera");
        if (node && node->camera() && enabledInScene(node, sceneRoot.get()))
        {
            scene->setMainCamera(node->camera());
        }
        else
        {
            bg2e_log_warning << "Invalid mainCamera reference '"
                << reader.getString("mainCamera").value_or("<invalid ID>")
                << "'. Looking for the first enabled camera." << bg2e_log_end;
            scene->configuredMainCamera();
        }
    }
    if (reader.getNode("mainPlayer"))
    {
        auto* node = referencedNode("mainPlayer");
        auto* player = node ? node->getComponent<PlayerControllerComponent>() : nullptr;
        if (!player && !reader.isNull("mainPlayer"))
        {
            bg2e_log_warning << "Invalid mainPlayer reference '"
                << reader.getString("mainPlayer").value_or("<invalid ID>")
                << "'. No initial player selected." << bg2e_log_end;
        }
        scene->setMainPlayer(player);
    }
    return scene;
}

std::shared_ptr<Scene> Scene::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& basePath,
    draw::Engine& engine, SceneLoadProgress* progress)
{
    auto result = deserialize(data, basePath, progress);
    result->rootNode()->loadResources(engine, progress);
    return result;
}

bool Scene::sceneHasCamera(Node* rootNode)
{
    if (!rootNode)
    {
        return false;
    }
    FindCameraVisitor findCamera;
    findCamera.findCameras(rootNode);
    return !findCamera.cameras().empty();
}

bool Scene::validateScene(Node* rootNode)
{
    // Add future checks here as additional independent calls, for example:
    //   return sceneHasCamera(rootNode) && sceneHasEnvironment(rootNode);
    return sceneHasCamera(rootNode);
}

Node* Scene::findTarget(const std::string& uuid) const
{
    return uuid.empty() ? nullptr : findByUuid(_sceneRoot.get(), uuid);
}

void Scene::setSceneRoot(std::shared_ptr<Node> sceneRoot)
{
    if (_simulation)
    {
        throw std::logic_error("Stop simulation before replacing the scene root");
    }
    if (!sceneRoot)
    {
        throw std::invalid_argument("Scene::setSceneRoot requires a non-null root");
    }
    if (sceneRoot->_scene != nullptr)
    {
        throw std::runtime_error("Scene::setSceneRoot(): The specified scene root is already added to an scene.");
    }

    if (_sceneRoot && _sceneRoot->_scene == this)
    {
        _explicitEnvironment = false;
        _mainEnvironment = nullptr;
        _selectedEnvironmentNode.reset();
        _selectedEnvironment.reset();
        _sceneRoot->_scene = nullptr;
    }
    ++*_mutationGeneration;
    _projectName.clear();
    _requestScene = {};
    _sceneRoot = sceneRoot;
    _textFonts.clear();
    _reloadTextFonts = false;
    invalidateTextFonts();
    _mainEnvironment = nullptr;
    _mainCameraNode.reset();
    _mainPlayerNode.reset();
    _playerSelected = false;
    _explicitEnvironment = false;
    _selectedEnvironmentNode.reset();
    _selectedEnvironment.reset();
    _sceneRoot->_scene = this;
    updateLights();
}

std::shared_ptr<Node> Scene::releaseSceneRoot()
{
    if (_simulation)
    {
        throw std::logic_error("Stop simulation before detaching the scene root");
    }
    _textFonts.clear();
    _reloadTextFonts = false;
    invalidateTextFonts();
    ++*_mutationGeneration;
    _projectName.clear();
    _requestScene = {};
    auto root = std::move(_sceneRoot);
    if (root)
    {
        root->_scene = nullptr;
    }
    _mainCameraNode.reset();
    _mainPlayerNode.reset();
    _playerSelected = false;
    _mainEnvironment = nullptr;
    _lightComponents.clear();
    _explicitEnvironment = false;
    _selectedEnvironmentNode.reset();
    _selectedEnvironment.reset();
    _lights.clear();
    _lightsChanged = true;
    return root;
}

void Scene::setMainCamera(CameraComponent* camera)
{
    if (!camera)
    {
        throw std::runtime_error("Scene::setMainCamera() - Invalid camera: nullptr");
    }
    FindNodeVisitor findCamera;
    if (_sceneRoot && findCamera.belongsToScene(camera->ownerNode(), _sceneRoot.get()))
    {
        // The camera belongs to the scene: set main camera
        _mainCameraNode = camera->ownerNode()->shared_from_this();
    }
    else
    {
        throw std::runtime_error("Scene::setMainCamera() - The camera node does not belong to this scene");
    }
}

bool Scene::isSimulating() const
{
    return _simulation != nullptr;
}

std::vector<PlayerControllerComponent*> Scene::players() const
{
    std::vector<PlayerControllerComponent*> result;
    const auto visit = [&](auto&& self, Node* node) -> void
    {
        if (!node || node->disabled())
        {
            return;
        }
        if (auto* player = node->getComponent<PlayerControllerComponent>())
        {
            result.push_back(player);
        }
        for (const auto& child : node->children())
        {
            self(self, child.get());
        }
    };
    visit(visit, _sceneRoot.get());
    return result;
}

bool Scene::hasPlayerSelection() const
{
    return _playerSelected;
}

void Scene::resetMainPlayerSelection()
{
    _playerSelected = false;
    _mainPlayerNode.reset();
}

PlayerControllerComponent* Scene::mainPlayer() const
{
    if (!_playerSelected)
    {
        auto available = players();
        return available.size() == 1 ? available.front() : nullptr;
    }
    auto node = _mainPlayerNode.lock();
    return node && node->scene() == this ? node->getComponent<PlayerControllerComponent>() : nullptr;
}

void Scene::setMainPlayer(PlayerControllerComponent* player)
{
    player = resolvePlayer(player, this);
    _playerSelected = true;
    _mainPlayerNode = player ? player->ownerNode()->shared_from_this() : nullptr;
}

PlayerControllerComponent* Scene::activePlayer() const
{
    auto player = _activePlayer.lock();
    return _simulation && player && enabledInScene(player->ownerNode(), _sceneRoot.get()) ? player.get() : nullptr;
}

void Scene::setActivePlayer(PlayerControllerComponent* player)
{
    if (!_simulation || (player && !enabledInScene(player->ownerNode(), _sceneRoot.get())))
    {
        throw std::invalid_argument("Active player requires an enabled node in the running scene");
    }
    player = resolvePlayer(player, this);
    auto previous = _activePlayer.lock();
    if (previous.get() == player)
    {
        return;
    }
    if (previous)
    {
        if (auto station = UIInteractionComponent::active(*this))
        {
            station->finish(false);
        }
        _simulation->releaseCursor();
        previous->deactivated();
    }
    _activePlayer.reset();
    if (player)
    {
        _activePlayer = std::dynamic_pointer_cast<PlayerControllerComponent>(player->shared_from_this());
        try
        {
            player->activated();
        }
        catch (...)
        {
            player->deactivated();
            _activePlayer.reset();
            throw;
        }
    }
}

CameraComponent* Scene::mainCamera()
{
    if (auto* player = activePlayer())
    {
        if (auto* camera = player->camera())
        {
            return camera;
        }
    }
    return configuredMainCamera();
}

CameraComponent* Scene::configuredMainCamera()
{
    if (auto node = _mainCameraNode.lock(); node && node->camera() && enabledInScene(node.get(), _sceneRoot.get()))
    {
        return node->camera();
    }

    FindCameraVisitor findCamera;
    findCamera.setIgnoreDisabled(true);
    if (_sceneRoot)
    {
        findCamera.findCameras(_sceneRoot.get());
    }
    for (const auto& candidate : findCamera.cameras())
    {
        if (auto camera = candidate.lock())
        {
            _mainCameraNode = camera->ownerNode()->shared_from_this();
            return camera.get();
        }
    }
    throw std::runtime_error("Scene::mainCamera() - No enabled cameras found in the scene");
}

EnvironmentComponent* Scene::mainEnvironment()
{
    if (!_sceneRoot)
    {
        return nullptr;
    }
    if (_explicitEnvironment)
    {
        auto node = _selectedEnvironmentNode.lock();
        auto component = _selectedEnvironment.lock();
        if (!node || !component || component->ownerNode() != node.get() || node->environment() != component.get())
        {
            return nullptr;
        }
        FindNodeVisitor find;
        find.setIgnoreDisabled(true);
        if (node->disabled() || !find.belongsToScene(node.get(), _sceneRoot.get()))
        {
            return nullptr;
        }
        return component.get();
    }
    FindNodeComponentVisitor<EnvironmentComponent> findEnvironment;
    findEnvironment.setIgnoreDisabled(true);
    auto envs = findEnvironment.find(_sceneRoot.get());
    if (envs.size() > 0)
    {
        if (auto envNode = envs.front().lock())
        {
            auto* component = envNode->environment();
            if (component)
            {
                setMainEnvironment(component);
                return component;
            }
        }
    }
    setMainEnvironment(nullptr);
    return nullptr;
}

void Scene::setMainEnvironment(EnvironmentComponent* environment)
{
    std::shared_ptr<Node> selected;
    if (environment)
    {
        auto* node = environment->ownerNode();
        FindNodeVisitor find;
        find.setIgnoreDisabled(true);
        if (!_sceneRoot || !node || node->environment() != environment ||
            !find.belongsToScene(node, _sceneRoot.get()))
        {
            throw std::invalid_argument("The active environment must belong to an enabled scene branch");
        }
        selected = node->shared_from_this();
    }
    else if (!_sceneRoot)
    {
        // An unattached Scene represents implicit renderer defaults until its
        // root is adopted. Do not freeze a default selection before loading.
        resetMainEnvironmentSelection();
        return;
    }
    _explicitEnvironment = _sceneRoot != nullptr;
    _mainEnvironment = nullptr;
    _selectedEnvironmentNode = std::move(selected);
    _selectedEnvironment = environment ?
        std::dynamic_pointer_cast<EnvironmentComponent>(environment->shared_from_this()) : nullptr;
}

void Scene::resetMainEnvironmentSelection()
{
    _explicitEnvironment = false;
    _mainEnvironment = nullptr;
    _selectedEnvironmentNode.reset();
    _selectedEnvironment.reset();
}

void Scene::updateLights()
{
    _lightComponents.clear();
    _lights.clear();
    FindNodeComponentVisitor<LightComponent> findLights;
    auto lightNodes = findLights.find(_sceneRoot.get());
    for (auto& l : lightNodes)
    {
        auto node = l.lock();
        if (!node)
        {
            continue;
        }
        auto lc = std::dynamic_pointer_cast<LightComponent>(node->light()->shared_from_this());
        if (lc.get() != nullptr)
        {
            _lightComponents.push_back(lc);
            _lights.push_back(&node->light()->light());
        }
    }
    _lightsChanged = true;
}

void Scene::updateEnvironment()
{
    if (_explicitEnvironment)
    {
        // Revalidate the weak selected owner; never promote an ignored sibling.
        mainEnvironment();
        return;
    }
    _mainEnvironment = nullptr;
    mainEnvironment();
}

void Scene::updateCamera()
{
    configuredMainCamera();
}

void Scene::updateAll()
{
    updateLights();
    updateEnvironment();
    updateCamera();
}

void Scene::willResize()
{
}

void Scene::didResize()
{
}

void Scene::willUpdate()
{
}

void Scene::didUpdate()
{
}

void Scene::willDraw()
{
}

void Scene::didDraw()
{
    _lightsChanged = false;
}

}
