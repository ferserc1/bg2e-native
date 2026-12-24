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

#include <bg2e/ui/LibraryWidgets.hpp>
#include <bg2e/ui/IconCaptureWidget.hpp>
#include <bg2e/ui/IconManager.hpp>
#include <bg2e/ui/UserInterface.hpp>
#include <bg2e/ui/JsonValueEditor.hpp>
#include <bg2e/ui/JsonViewer.hpp>
#include <bg2e/ui/ModalDialog.hpp>
#include <bg2e/app/FileDialog.hpp>

#include "LibraryWidgetControls.hpp"

#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/db/LibraryPrefab.hpp>
#include <bg2e/draw/DrawableCache.hpp>
#include <bg2e/draw/RenderSettingsPreferences.hpp>
#include <bg2e/draw/SettingsCodec.hpp>
#include <bg2e/geo/plane.hpp>
#include <bg2e/manipulation/SelectionManager.hpp>
#include <bg2e/scene/BoundingBox.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/LightComponent.hpp>
#include <bg2e/utils/OffscreenCapture.hpp>
#include <bg2e/utils/SceneCameraUtils.hpp>
#include <bg2e/utils/ViewpointAnalyzer.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <set>
#include <unordered_map>
#include <cctype>

namespace bg2e::ui {
namespace {

std::vector<uint8_t> cropIcon(gpu::Image& image, glm::vec4 region, uint32_t size)
{
    const auto format = image.pixelFormat();
    const bool bgra = format == gpu::PixelFormat::B8G8R8A8_UNORM || format == gpu::PixelFormat::B8G8R8A8_SRGB;
    if (!bgra && format != gpu::PixelFormat::R8G8B8A8_UNORM && format != gpu::PixelFormat::R8G8B8A8_SRGB)
    {
        throw std::runtime_error("The viewport color format cannot be captured");
    }
    std::vector<uint8_t> source;
    image.readPixels(source, image.fullRange(), gpu::ImageLayout::TransferSrc);
    const int width = int(image.width());
    const int height = int(image.height());
    if (width <= 0 || height <= 0 || source.size() != std::size_t(width) * height * 4)
    {
        throw std::runtime_error("The viewport returned invalid image data");
    }
    const float left = region.x * width;
    const float top = region.y * height;
    const float step = std::min(region.z * width, region.w * height) / size;
    std::vector<uint8_t> output(std::size_t(size) * size * 4);
    for (uint32_t y = 0; y < size; ++y)
    {
        for (uint32_t x = 0; x < size; ++x)
        {
            const float sx = std::clamp(left + (x + .5f) * step - .5f, 0.f, float(width - 1));
            const float sy = std::clamp(top + (y + .5f) * step - .5f, 0.f, float(height - 1));
            const int ix = int(sx);
            const int iy = int(sy);
            const int nx = std::min(ix + 1, width - 1);
            const int ny = std::min(iy + 1, height - 1);
            const auto pixel = [&](int px, int py, int channel)
            {
                return float(source[(std::size_t(py) * width + px) * 4 + channel]);
            };
            for (int channel = 0; channel < 3; ++channel)
            {
                const int c = bgra ? 2 - channel : channel;
                const auto upper = std::lerp(pixel(ix, iy, c), pixel(nx, iy, c), sx - ix);
                const auto lower = std::lerp(pixel(ix, ny, c), pixel(nx, ny, c), sx - ix);
                output[(std::size_t(y) * size + x) * 4 + channel] = uint8_t(std::lround(std::lerp(upper, lower, sy - iy)));
            }
            output[(std::size_t(y) * size + x) * 4 + 3] = 255;
        }
    }
    return output;
}

std::shared_ptr<utils::OffscreenCapture> sharedIconRenderer(draw::Engine& engine)
{
    // Library widgets and their renderer callbacks run on the application thread.
    static std::unordered_map<draw::Engine*, std::weak_ptr<utils::OffscreenCapture>> renderers;
    std::erase_if(renderers, [](const auto& entry) { return entry.second.expired(); });
    auto& entry = renderers[&engine];
    if (auto existing = entry.lock())
    {
        return existing;
    }
    auto renderer = std::make_shared<utils::OffscreenCapture>(engine);
    entry = renderer;
    return renderer;
}

enum class IconSubject { LibraryModel, SceneSelection, MaterialFigure, MaterialPlane };

std::shared_ptr<scene::Node> drawableNode(std::shared_ptr<draw::Drawable> drawable)
{
    if (!drawable)
    {
        throw std::runtime_error("Could not load the preview model");
    }
    auto node = std::make_shared<scene::Node>("Icon preview");
    node->addComponent(std::make_shared<scene::DrawableComponent>(std::move(drawable)));
    return node;
}

void copyDrawables(scene::Node& source, scene::Node& preview, draw::Engine& engine)
{
    if (!source.enabled())
    {
        return;
    }
    for (const auto& sourceComponent : source.orderedComponents())
    {
        const auto* component = dynamic_cast<const scene::DrawableRenderComponent*>(sourceComponent.get());
        if (!component || !component->isSceneGeometry() || !component->renderable() ||
            !component->resourcesLoaded() || component->submeshesCount() == 0)
        {
            continue;
        }

        std::shared_ptr<scene::Component> renderable;
        if (const auto* instance = dynamic_cast<const scene::DrawableInstanceComponent*>(component))
        {
            renderable = instance->clone();
        }
        else if (const auto* owner = dynamic_cast<const scene::DrawableComponent*>(component))
        {
            const auto& handle = owner->resourceHandle();
            if (const auto cache = handle.context(); cache && &cache->engine() == &engine)
            {
                auto instance = std::make_shared<scene::DrawableInstanceComponent>();
                if (instance->setResource(*cache, handle).ok() && instance->resourcesLoaded())
                {
                    instance->setRayTracingEnabled(component->rayTracingEnabled());
                    renderable = std::move(instance);
                }
            }
        }
        if (!renderable)
        {
            const auto geometry = component->geometry();
            if (!geometry)
            {
                continue;
            }
            auto drawable = std::make_shared<draw::Drawable>();
            drawable->setMesh(std::make_shared<draw::Drawable::Mesh>(*geometry));
            drawable->setRayTracingEnabled(component->rayTracingEnabled());
            for (uint32_t index = 0; index < component->submeshesCount(); ++index)
            {
                drawable->setMaterial(component->effectiveMaterial(index), index);
                drawable->setSubmeshTransform(component->submeshTransform(index), index);
                drawable->setSubmeshVisibility(component->submeshVisibility(index), index);
            }
            drawable->load(&engine);
            renderable = std::make_shared<scene::DrawableComponent>(std::move(drawable));
        }
        auto copy = std::make_shared<scene::Node>("Icon selection drawable");
        copy->addComponent(std::move(renderable));
        copy->addComponent(std::make_shared<scene::TransformComponent>(source.worldMatrix()));
        preview.addChild(std::move(copy));
    }
    for (const auto& child : source.children())
    {
        copyDrawables(*child, preview, engine);
    }
}

utils::CameraCandidate frameIcon(scene::Node& root, scene::CameraComponent* camera,
    bool bestView, bool plane, draw::Engine& engine)
{
    const scene::BoundingBox bounds(&root);
    if (!bounds.isValid())
    {
        throw std::runtime_error("The preview contains no visible geometry");
    }

    const float fov = utils::cameraVerticalFieldOfView(camera);
    if (bestView && !plane)
    {
        utils::ViewpointAnalyzer analyzer(&engine);
        auto config = analyzer.config();
        config.width = config.height = 48;
        config.fieldOfView = {fov, fov, 1, false};
        analyzer.setConfig(config);
        const auto samples = analyzer.analyze(&root);
        if (const auto* best = analyzer.bestSample(samples))
        {
            auto result = best->camera;
            result.viewMatrix = glm::lookAtRH(result.position, result.target, glm::vec3(0.f, 1.f, 0.f));
            result.projectionMatrix = glm::perspectiveRH_ZO(glm::radians(result.fieldOfView),
                1.f, result.nearPlane, result.farPlane);
            return result;
        }
    }

    const auto orientation = camera ? glm::inverse(camera->viewMatrix()) : glm::mat4(1.f);
    const auto forward = plane ? glm::vec3(0.f, 0.f, -1.f) : -glm::normalize(glm::vec3(orientation[2]));
    const auto up = plane ? glm::vec3(0.f, 1.f, 0.f) : glm::normalize(glm::vec3(orientation[1]));
    utils::CameraCandidate result;
    result.target = bounds.center();
    result.fieldOfView = fov;
    const float radius = std::max(glm::length(bounds.halfSize()), 1e-4f);
    const float angle = glm::radians(fov);
    result.distance = plane ? std::max(bounds.size().x, bounds.size().y) / (2.f * std::tan(angle * 0.5f))
        : radius * 1.10f / std::sin(angle * 0.5f);
    result.position = result.target - forward * result.distance;
    result.nearPlane = std::max(result.distance * 0.001f, result.distance - radius * 1.05f);
    result.farPlane = result.distance + radius * 1.05f;
    result.viewMatrix = glm::lookAtRH(result.position, result.target, up);
    result.projectionMatrix = glm::perspectiveRH_ZO(angle, 1.f, result.nearPlane, result.farPlane);
    return result;
}

}

struct LibraryEditor::Impl {
    LibraryBrowser browser;
    LibraryMaterialEditor material;
    LibraryResourcesDialog resources;
    JsonValueEditor metadata;
    ModalDialog confirmation;
    std::shared_ptr<db::LibraryEditSession> session;
    std::optional<db::LibraryImportPlan> pendingImport;
    std::optional<db::LibraryRemovalReview> pendingRemoval;
    std::optional<lib::NodeHandle> importParent;
    std::shared_ptr<void> stagingOwner;
    bool addFromSceneEnabled = true;
    lib::NodeHandle tabMaterial;
    std::function<void()> addFromScene;
    std::function<void(std::optional<lib::NodeHandle>)> addPrefabFromScene;
    std::string status;
    std::string propertyStatus;
    lib::NodeHandle propertyTarget;
    db::LibraryNodeEdit propertyDraft;
    bool automaticPropertyId = false;
    CaptureContext captureContext;
    draw::Engine* captureEngine = nullptr;
    std::shared_ptr<utils::OffscreenCapture> captureRenderer;
    std::filesystem::path previewFile;
    std::shared_ptr<scene::Node> previewFigure;
    std::set<std::filesystem::path> replacedIcons;
    bool capturePending = false;
    lib::NodeHandle viewportTarget;
    IconCaptureWidget captureWidget;
    uint32_t viewportIconSize = 0;
    int captureMode = 0;


    std::shared_ptr<scene::Node> preparePreview(IconSubject subject, const lib::Node& target,
        manipulation::SelectionManager* selection, draw::Engine& engine)
    {
        if (subject == IconSubject::LibraryModel)
        {
            return drawableNode(db::loadDrawableBg2(static_cast<const lib::ModelNode&>(target).file().resolvedPath(), engine));
        }
        if (subject == IconSubject::SceneSelection)
        {
            if (selection)
            {
                for (const auto& weak : selection->selectedNodes())
                {
                    if (const auto source = weak.lock())
                    {
                        auto root = std::make_shared<scene::Node>("Icon selection");
                        copyDrawables(*source, *root, engine);
                        if (scene::BoundingBox(root.get()).isValid())
                        {
                            return root;
                        }
                    }
                }
            }
            throw std::runtime_error("Select a scene node with visible geometry");
        }

        base::MaterialAttributes attributes;
        static_cast<const lib::MaterialNode&>(target).materialModifier().apply(attributes);
        if (subject == IconSubject::MaterialFigure)
        {
            // Keep the drawable's owning component alive between captures.
            auto* component = previewFigure ? previewFigure->drawable() : nullptr;
            auto drawable = component ? component->drawable() : nullptr;
            if (!drawable || drawable->engine() != &engine || !drawable->isLoaded())
            {
                const auto file = previewFile.empty()
                    ? base::PlatformTools::assetPath() / "material-preview.bg2" : previewFile;
                drawable = db::loadDrawableBg2(file, engine);
                previewFigure = drawableNode(drawable);
            }
            for (uint32_t index = 0; index < drawable->submeshesCount(); ++index)
            {
                drawable->setMaterial(attributes, index);
            }
            drawable->updateMaterials();
            return previewFigure;
        }

        auto plane = std::make_shared<draw::Drawable>();
        plane->setMesh(geo::createPlane(2.f, 2.f));
        plane->setMaterial(attributes);
        plane->load(&engine);
        auto root = std::make_shared<scene::Node>("Material swatch");
        auto surface = drawableNode(std::move(plane));
        auto transform = std::make_shared<scene::TransformComponent>();
        transform->setRotation(glm::radians(90.f), 1.f, 0.f, 0.f);
        surface->addComponent(std::move(transform));
        root->addChild(std::move(surface));
        auto light = std::make_shared<scene::LightComponent>();
        light->light().setType(base::Light::TypeDirectional);
        auto lightTransform = std::make_shared<scene::TransformComponent>();
        lightTransform->setRotation(glm::radians(180.f), 0.f, 1.f, 0.f);
        auto lightNode = std::make_shared<scene::Node>("Swatch light");
        lightNode->addComponent(std::move(lightTransform));
        lightNode->addComponent(std::move(light));
        root->addChild(std::move(lightNode));
        return root;
    }

    static void startRenderCapture(const std::shared_ptr<Impl>& editorState,
        const lib::NodeHandle& target, IconSubject subject, uint32_t size,
        const IconRenderOptions& renderOptions)
    {
        const bool isPlane = subject == IconSubject::MaterialPlane;
        const auto frames = renderOptions.frames;
        const auto bestView = renderOptions.bestView;
        std::optional<gpu::Color> background;
        if (const auto& color = renderOptions.flatBackground)
        {
            background.emplace(color->r, color->g, color->b, color->a);
        }
        const auto catalog = editorState->session;
        const auto weak = std::weak_ptr(editorState);
        editorState->capturePending = true;
        try
        {
            editorState->captureContext(
                [weak, catalog, target, subject, size, frames, bestView, isPlane, background](
                    draw::Renderer& renderer, manipulation::SelectionManager* selection, scene::CameraComponent* camera)
                {
                    const auto editor = weak.lock();
                    if (!editor)
                    {
                        return;
                    }
                    editor->capturePending = false;
                    if (editor->session != catalog || !target.get())
                    {
                        return;
                    }
                    try
                    {
                        auto* deferred = dynamic_cast<draw::RendererDeferred*>(&renderer);
                        auto* engine = deferred ? deferred->queue().engine() : nullptr;
                        if (!engine)
                        {
                            throw std::runtime_error("The scene renderer is unavailable");
                        }
                        if (editor->captureEngine != engine)
                        {
                            editor->captureRenderer = sharedIconRenderer(*engine);
                            editor->previewFigure.reset();
                            editor->captureEngine = engine;
                        }
                        auto root = editor->preparePreview(subject, *target.get(), selection, *engine);
                        const auto view = frameIcon(*root, camera, bestView, isPlane, *engine);
                        if (isPlane)
                        {
                            root->children().back()->getComponent<scene::TransformComponent>()->setTranslation(view.position);
                        }
                        auto environment = deferred->configuration().environment;
                        if (auto* generator = deferred->environmentGenerator())
                        {
                            environment = generator->resources();
                        }
                        draw::RenderSettingsPreferences settings;
                        settings.bind(renderer);
                        auto graphics = draw::SettingsCodec::serialize(settings.catalog());
                        auto& components = graphics->objectValue().at("components")->listValue();
                        std::erase_if(components, [](const auto& component)
                        {
                            return component->objectValue().at("id")->stringValue().starts_with("environment.generator.");
                        });
                        const auto image = editor->captureRenderer->capture({root, view.viewMatrix,
                            view.projectionMatrix, {size, size}, frames, environment, background, graphics,
                            utils::OffscreenCaptureLens{view.nearPlane, view.farPlane, glm::radians(view.fieldOfView)}});

                        editor->publishIcon(catalog, target, image, size);
                    }
                    catch (const std::exception& error)
                    {
                        editor->propertyStatus = error.what();
                    }
                },
                [weak]
                {
                    if (const auto editor = weak.lock())
                    {
                        editor->capturePending = false;
                        editor->propertyStatus = "The renderer changed before the capture";
                    }
                });
        }
        catch (...)
        {
            editorState->capturePending = false;
            throw;
        }
    }

    void publishIcon(const std::shared_ptr<db::LibraryEditSession>& catalog,
        const lib::NodeHandle& target, std::span<const uint8_t> image, uint32_t size)
    {
        report(catalog->updateNodeIcon(target, image, size, size));
        replacedIcons.insert(target.get()->icon().resolvedPath());
        if (propertyTarget.get() == target.get())
        {
            propertyDraft.icon.reset();
            propertyStatus = status;
        }
    }

    static void completeViewportCapture(const std::shared_ptr<Impl>& editor,
        const std::shared_ptr<db::LibraryEditSession>& catalog, const lib::NodeHandle& target,
        glm::vec4 region, uint32_t size, std::chrono::steady_clock::time_point deadline,
        const std::function<void()>& canceled)
    {
        editor->captureContext([weak = std::weak_ptr(editor), catalog, target, region, size, deadline, canceled](
            auto& renderer, auto*, auto*)
        {
            const auto owner = weak.lock();
            if (!owner)
            {
                return;
            }
            try
            {
                auto& deferred = dynamic_cast<draw::RendererDeferred&>(renderer);
                if (owner->session != catalog || !target.get())
                {
                    deferred.cancelSceneColorCapture();
                    deferred.takeSceneColorCapture();
                    canceled();
                    return;
                }
                if (deferred.sceneColorCapturePending())
                {
                    if (std::chrono::steady_clock::now() >= deadline)
                    {
                        deferred.cancelSceneColorCapture();
                        throw std::runtime_error("The viewport did not render a frame for capture");
                    }
                    completeViewportCapture(owner, catalog, target, region, size, deadline, canceled);
                    return;
                }
                auto image = deferred.takeSceneColorCapture();
                if (!image)
                {
                    throw std::runtime_error("The renderer did not produce a viewport capture");
                }
                owner->publishIcon(catalog, target, cropIcon(*image, region, size), size);
                owner->capturePending = false;
            }
            catch (const std::exception& error)
            {
                owner->capturePending = false;
                owner->propertyStatus = error.what();
            }
        }, canceled);
    }

    std::optional<lib::NodeHandle> parent()
    {
        if (const auto* group = browser.currentGroup())
        {
            return session->handle(*group);
        }
        return std::nullopt;
    }

    void report(const db::LibraryEditResult& result)
    {
        status.clear();
        for (const auto& warning : result.warnings)
        {
            status += warning.message + "\n";
        }
    }

    void selectAdded(const db::LibraryEditResult& result)
    {
        report(result);
        browser.clearSelection();
        browser.setSearch({});
        for (const auto& handle : result.added)
        {
            if (const auto* node = handle.get())
            {
                browser.select(*node, true);
            }
        }
    }

    void clearConfirmation()
    {
        pendingImport.reset();
        pendingRemoval.reset();
        importParent.reset();
        stagingOwner.reset();
    }

    void drawConfirmation()
    {
        confirmation.draw([this]
        {
            if (pendingImport)
            {
                ImGui::TextUnformatted("These models have conflicting destination folders:");
                for (const auto& collision : pendingImport->collisions())
                {
                    ImGui::TextWrapped("%s → %s", collision.source.generic_string().c_str(),
                        collision.destinationFolder.generic_string().c_str());
                }
                ImGui::Text("Models available to import: %zu", pendingImport->importCount());
                if (pendingImport->importCount() != 0 && ImGui::Button("Import remaining"))
                {
                    try
                    {
                        selectAdded(session->importModels(importParent, *pendingImport));
                        confirmation.close();
                    }
                    catch (const std::exception& error)
                    {
                        status = error.what();
                    }
                }
            }
            else if (pendingRemoval)
            {
                if (!pendingRemoval->nonemptyGroups.empty())
                {
                    ImGui::TextUnformatted("These groups contain entries and must be kept:");
                    for (const auto& handle : pendingRemoval->nonemptyGroups)
                    {
                        if (const auto* node = handle.get())
                        {
                            ImGui::BulletText("%s", detail::libraryNodeLabel(*node).c_str());
                        }
                    }
                }
                if (!pendingRemoval->removable.empty())
                {
                    ImGui::TextWrapped("Remove %zu catalog entries? This cannot be undone. Their files will remain on disk.",
                        pendingRemoval->removable.size());
                    if (ImGui::Button("Remove Entries"))
                    {
                        try
                        {
                            report(session->removeNodes(pendingRemoval->removable));
                            browser.clearSelection();
                            confirmation.close();
                        }
                        catch (const std::exception& error)
                        {
                            status = error.what();
                        }
                    }
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                confirmation.close();
            }
            if (!status.empty())
            {
                ImGui::TextWrapped("%s", status.c_str());
            }
        });
        if (!confirmation.isOpen())
        {
            clearConfirmation();
        }
    }
};

LibraryEditor::LibraryEditor() : _impl(std::make_shared<Impl>())
{
    _impl->metadata.setTitle("Edit Metadata");
    _impl->browser.setShowHidden(true);
}

LibraryEditor::~LibraryEditor() = default;

void LibraryEditor::setSession(std::shared_ptr<db::LibraryEditSession> session)
{
    if (_impl->session != session)
    {
        _impl->resources.close();
        _impl->metadata.close();
        _impl->confirmation.close();
        _impl->clearConfirmation();
        _impl->material.setTarget({}, {});
        _impl->tabMaterial = {};
        _impl->propertyTarget = {};
        _impl->propertyDraft = {};
        _impl->automaticPropertyId = false;
        _impl->viewportIconSize = 0;
        _impl->captureWidget.cancelRegion();
        _impl->propertyStatus.clear();
        _impl->session = std::move(session);
        _impl->status.clear();
        if (_impl->session)
        {
            _impl->browser.setLibrary(
                std::shared_ptr<const lib::Library>(_impl->session, &_impl->session->library()),
                _impl->session->path());
            for (const auto& warning : _impl->session->loadWarnings())
            {
                _impl->status += warning.message + "\n";
            }
        }
        else
        {
            _impl->browser.setLibrary({});
        }
    }
}

LibraryBrowser& LibraryEditor::browser()
{
    return _impl->browser;
}

LibraryMaterialEditor& LibraryEditor::materialEditor()
{
    return _impl->material;
}

void LibraryEditor::onAddFromScene(std::function<void()> callback)
{
    _impl->addFromScene = std::move(callback);
}

void LibraryEditor::onAddPrefabFromScene(std::function<void(std::optional<lib::NodeHandle>)> callback)
{
    _impl->addPrefabFromScene = std::move(callback);
}

void LibraryEditor::setAddFromSceneEnabled(bool enabled)
{
    _impl->addFromSceneEnabled = enabled;
}

void LibraryEditor::setCaptureContext(CaptureContext context)
{
    _impl->captureContext = std::move(context);
}

void LibraryEditor::setMaterialPreviewModel(std::filesystem::path file)
{
    _impl->previewFile = std::move(file);
    _impl->previewFigure.reset();
}

void LibraryEditor::importModels(const std::vector<db::LibraryModelImport>& models, std::shared_ptr<void> stagingOwner)
{
    if (!_impl->session || models.empty() || _impl->resources.isOpen() || _impl->confirmation.isOpen() ||
        _impl->metadata.isOpen())
    {
        return;
    }
    try
    {
        auto plan = _impl->session->planImport(models);
        const auto parent = _impl->parent();
        if (plan.collisions().empty())
        {
            _impl->selectAdded(_impl->session->importModels(parent, plan));
        }
        else
        {
            _impl->status.clear();
            _impl->importParent = parent;
            _impl->pendingImport = std::move(plan);
            _impl->stagingOwner = std::move(stagingOwner);
            _impl->confirmation.setTitle("Import Library Models");
            _impl->confirmation.open();
        }
    }
    catch (const std::exception& error)
    {
        _impl->status = error.what();
    }
}

void LibraryEditor::openResources()
{
    if (_impl->session && !_impl->confirmation.isOpen() && !_impl->metadata.isOpen())
    {
        try
        {
            _impl->resources.open(_impl->session, _impl->parent());
        }
        catch (const std::exception& error)
        {
            _impl->status = error.what();
        }
    }
}

bool LibraryEditor::hasOpenDialog() const
{
    return _impl->metadata.isOpen() || _impl->confirmation.isOpen() || _impl->resources.isOpen();
}

void LibraryEditor::drawBrowser(UserInterface& ui)
{
    if (ui.initialized())
    {
        for (const auto& path : _impl->replacedIcons)
        {
            ui.icons().invalidate(path);
        }
        _impl->replacedIcons.clear();
    }
    ImGui::PushID(this);
    ImGui::BeginDisabled(_impl->resources.isOpen());
    const auto editMenu = [this]
    {
        try
        {
            if (ImGui::MenuItem("New Group"))
            {
                db::LibraryNodeEdit edit;
                edit.name = "New group";
                _impl->selectAdded(_impl->session->createGroup(_impl->parent(), edit));
            }
            if (ImGui::MenuItem("New Material"))
            {
                db::LibraryNodeEdit edit;
                edit.name = "New material";
                _impl->selectAdded(_impl->session->createMaterial(_impl->parent(),
                    edit, _impl->material.newMaterialModifier()));
            }
            if (ImGui::MenuItem("Import BG2"))
            {
                std::vector<db::LibraryModelImport> models;
                for (const auto& path : app::FileDialog::getOpenFilePaths({{"BG2 models", "bg2"}}))
                {
                    models.push_back({path, {}});
                }
                importModels(models);
            }
            if (_impl->session->snapshot())
            {
                if (ImGui::MenuItem("Import Prefab"))
                {
                    const auto file = app::FileDialog::getOpenFilePath({{"Scene prefabs", "json,bg2scene,bg2e,vitscnj"}});
                    if (!file.empty())
                    {
                        _impl->selectAdded(db::LibraryPrefab::importFile(*_impl->session, _impl->parent(), file,
                            db::LibraryResolver::forDocument(file), file.stem().string()));
                    }
                }
            }
            if (_impl->addPrefabFromScene || _impl->session->snapshot())
            {
                if (ImGui::BeginMenu("Add From Scene", _impl->addFromSceneEnabled))
                {
                    const bool model = ImGui::MenuItem("As Model", nullptr, false, bool(_impl->addFromScene));
                    const bool prefab = ImGui::MenuItem("As Prefab", nullptr, false, bool(_impl->addPrefabFromScene));
                    ImGui::EndMenu();
                    if (model)
                    {
                        _impl->addFromScene();
                    }
                    if (prefab)
                    {
                        _impl->addPrefabFromScene(_impl->parent());
                    }
                }
            }
            else if (_impl->addFromScene)
            {
                if (ImGui::MenuItem("Add From Scene", nullptr, false, _impl->addFromSceneEnabled))
                {
                    const auto callback = _impl->addFromScene;
                    callback();
                }
            }
            const auto selected = _impl->browser.selection();
            if (selected.size() == 1 && ImGui::MenuItem("Duplicate"))
            {
                const auto result = _impl->session->duplicateNode(_impl->session->handle(*selected.front()));
                _impl->report(result);
                _impl->browser.select(*result.added.front().get());
            }
            if (!selected.empty())
            {
                if (ImGui::MenuItem("Remove"))
                {
                    std::vector<lib::NodeHandle> handles;
                    for (const auto* node : selected)
                    {
                        handles.push_back(_impl->session->handle(*node));
                    }
                    _impl->status.clear();
                    _impl->pendingRemoval = _impl->session->reviewRemoval(handles);
                    _impl->confirmation.setTitle("Remove Library Entries");
                    _impl->confirmation.open();
                }
            }
        }
        catch (const std::exception& error)
        {
            _impl->status = error.what();
        }
    };
    _impl->browser.draw(ui, _impl->session ? std::function<void()>(editMenu) : std::function<void()>{},
        _impl->status);
    ImGui::EndDisabled();
    ImGui::PopID();
}

void LibraryEditor::drawProperties()
{
    if (!_impl->session)
    {
        ImGui::TextUnformatted("Open a library to edit its properties.");
        return;
    }
    const auto selected = _impl->browser.selection();
    const auto* node = selected.empty() ? _impl->browser.currentGroup() : selected.front();
    if (!node || selected.size() > 1)
    {
        ImGui::TextUnformatted(node ? "Select one entry to edit its properties." : "No entry selected.");
        return;
    }
    ImGui::PushID(node);
    ImGui::BeginDisabled(_impl->resources.isOpen());
    try
    {
        if (_impl->propertyTarget.get() != node)
        {
            _impl->propertyTarget = _impl->session->handle(*node);
            _impl->propertyDraft = {};
            _impl->automaticPropertyId = false;
            _impl->propertyStatus.clear();
        }
        const auto target = _impl->propertyTarget;
        auto& edit = _impl->propertyDraft;
        const auto text = [](const char* label, const std::string& persisted, std::optional<std::string>& change)
        {
            auto value = change.value_or(persisted);
            if (!detail::editString(label, value))
            {
                return false;
            }
            if (value == persisted)
            {
                change.reset();
            }
            else
            {
                change = std::move(value);
            }
            return true;
        };
        ImGui::SeparatorText("Identity");
        if (text("Name", node->name(), edit.name) &&
            (_impl->automaticPropertyId || edit.id.value_or(node->id()).empty()))
        {
            auto id = edit.name.value_or(node->name());
            for (auto& ch : id)
            {
                ch = ch == ' ' ? '_' : static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            }
            if (id == node->id())
            {
                edit.id.reset();
            }
            else
            {
                edit.id = std::move(id);
            }
            _impl->automaticPropertyId = true;
        }
        if (text("ID", node->id(), edit.id))
        {
            _impl->automaticPropertyId = false;
        }
        text("UUID", node->uuid(), edit.uuid);

        const auto path = _impl->session->library().idPath(*node);
        ImGui::TextUnformatted("Library path");
        ImGui::SameLine();
        ImGui::BeginDisabled(path.empty());
        if (ImGui::Button("Copy"))
        {
            ImGui::SetClipboardText(path.c_str());
        }
        ImGui::EndDisabled();
        ImGui::TextWrapped("%s", path.empty() ? "Set unique IDs for this entry and its groups." : path.c_str());
        if (edit.id)
        {
            ImGui::TextDisabled("Apply to update the path.");
        }

        ImGui::SeparatorText("Appearance");
        bool hidden = edit.hidden.value_or(node->hidden());
        if (ImGui::Checkbox("Hidden", &hidden))
        {
            edit.hidden = hidden == node->hidden() ? std::nullopt : std::optional<bool>(hidden);
        }
        const auto icon = edit.icon.value_or(node->icon());
        if (!icon.path().empty())
        {
            ImGui::TextWrapped("Icon: %s%s", icon.path().generic_string().c_str(),
                icon.status() == lib::ResourceStatus::Broken ? " (missing)" : "");
            if (ImGui::Button("Clear Icon"))
            {
                edit.icon = lib::ResourceReference{};
            }
            ImGui::SameLine();
        }
        if (ImGui::Button("Choose Icon"))
        {
            const auto path = app::FileDialog::getOpenFilePath(app::FileDialog::imageFilters);
            if (!path.empty())
            {
                edit.icon = lib::ResourceReference(path);
            }
        }

        if (_impl->captureContext)
        {
            ImGui::SeparatorText("Capture Icon");
            const char* modes[] = {"Scene selection", "Library model", "Material figure", "Material plane", "Viewport region"};
            const bool isModel = node->type() == lib::NodeType::Model;
            const bool isMaterial = node->type() == lib::NodeType::Material;
            if ((_impl->captureMode == 1 && !isModel) || (_impl->captureMode >= 2 && _impl->captureMode <= 3 && !isMaterial))
            {
                _impl->captureMode = 0;
            }
            if (ImGui::BeginCombo("Source", modes[_impl->captureMode]))
            {
                for (int mode = 0; mode < 5; ++mode)
                {
                    if ((mode == 0 || mode == 4 || (mode == 1 && isModel) || (mode >= 2 && isMaterial)) &&
                        ImGui::Selectable(modes[mode], _impl->captureMode == mode))
                    {
                        _impl->captureMode = mode;
                    }
                }
                ImGui::EndCombo();
            }
            const auto iconSize = _impl->captureWidget.drawSizeSelector();
            const bool isViewport = _impl->captureMode == 4;
            const bool isPlane = _impl->captureMode == 3;
            const auto renderOptions = isViewport ? IconRenderOptions{} :
                _impl->captureWidget.drawRenderOptions(!isPlane, !isPlane);
            const bool requiresMaterialSave = !isViewport && _impl->captureMode >= 2 && _impl->material.hasPendingChanges();
            ImGui::BeginDisabled(requiresMaterialSave || _impl->capturePending);
            const bool start = ImGui::Button(isViewport ? "Select Capture Region" : "Capture & Save");
            ImGui::EndDisabled();
            if (requiresMaterialSave)
            {
                ImGui::TextWrapped("Apply the material changes before capturing its icon.");
            }
            if (start && isViewport)
            {
                _impl->viewportTarget = target;
                _impl->viewportIconSize = iconSize;
                _impl->captureWidget.beginRegion();
            }
            if (start && !isViewport)
            {
                constexpr IconSubject subjects[] = {IconSubject::SceneSelection, IconSubject::LibraryModel,
                    IconSubject::MaterialFigure, IconSubject::MaterialPlane};
                const auto subject = subjects[_impl->captureMode];
                const auto size = iconSize;
                Impl::startRenderCapture(_impl, target, subject, size, renderOptions);
            }
        }

        ImGui::SeparatorText("Metadata");
        JsonViewer::draw("##metadata-viewer", node->metadata().get());
        if (ImGui::Button("Edit Metadata"))
        {
            _impl->metadata.open(node->metadata(), [this, target](auto value)
            {
                db::LibraryNodeEdit edit;
                edit.metadata = std::move(value);
                _impl->report(_impl->session->updateNode(target, edit));
            });
        }

        ImGui::SeparatorText("Save Properties");
        const bool dirty = edit.id || edit.uuid || edit.name || edit.hidden || edit.icon;
        ImGui::TextWrapped("%s", dirty ? "Unapplied changes. Apply & Save writes them to the library."
                                       : "No unapplied changes.");
        ImGui::BeginDisabled(!dirty);
        const bool apply = ImGui::Button("Apply & Save");
        ImGui::SameLine();
        const bool revert = ImGui::Button("Revert");
        ImGui::EndDisabled();
        if (apply)
        {
            const auto result = _impl->session->updateNode(target, edit);
            _impl->propertyStatus.clear();
            for (const auto& warning : result.warnings)
            {
                _impl->propertyStatus += warning.message + "\n";
            }
        }
        if (apply || revert)
        {
            edit = {};
            _impl->automaticPropertyId = false;
            if (revert)
            {
                _impl->propertyStatus.clear();
            }
        }
    }
    catch (const std::exception& error)
    {
        _impl->propertyStatus = error.what();
    }
    ImGui::EndDisabled();
    if (!_impl->propertyStatus.empty())
    {
        ImGui::TextWrapped("%s", _impl->propertyStatus.c_str());
    }
    ImGui::PopID();
}

void LibraryEditor::drawMaterial()
{
    const auto selected = _impl->browser.selection();
    const auto* node = selected.size() == 1 ? selected.front() : nullptr;
    if (_impl->session && dynamic_cast<const lib::MaterialNode*>(node))
    {
        _impl->material.setTarget(_impl->session, _impl->session->handle(*node));
    }
    else
    {
        _impl->material.setTarget({}, {});
    }
    ImGui::BeginDisabled(_impl->resources.isOpen());
    _impl->material.draw();
    ImGui::EndDisabled();
}

void LibraryEditor::drawInspectorTabs(const std::function<void()>& drawScene)
{
    const auto selected = _impl->browser.selection();
    const auto* material = selected.size() == 1 && _impl->session
        ? dynamic_cast<const lib::MaterialNode*>(selected.front()) : nullptr;
    const bool changed = material != _impl->tabMaterial.get();
    ImGui::PushID(this);
    if (ImGui::BeginTabBar("##library-inspector"))
    {
        if (ImGui::BeginTabItem("Scene", nullptr, material ? 0 : ImGuiTabItemFlags_SetSelected))
        {
            if (drawScene)
            {
                drawScene();
            }
            ImGui::EndTabItem();
        }
        if (material && ImGui::BeginTabItem("Material", nullptr, changed ? ImGuiTabItemFlags_SetSelected : 0))
        {
            drawMaterial();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
        if (changed)
        {
            _impl->tabMaterial = material ? _impl->session->handle(*material) : lib::NodeHandle{};
        }
    }
    ImGui::PopID();
}

bool LibraryEditor::captureInProgress() const
{
    return _impl->capturePending || _impl->captureWidget.selectingRegion();
}

void LibraryEditor::releaseCaptureResources()
{
    _impl->viewportIconSize = 0;
    _impl->captureWidget.cancelRegion();
    _impl->captureRenderer.reset();
    _impl->previewFigure.reset();
    _impl->captureEngine = nullptr;
}

void LibraryEditor::drawViewportCapture(float left, float top, float right, float bottom)
{
    if (!_impl->viewportIconSize)
    {
        return;
    }
    const auto target = _impl->viewportTarget;
    if (!target.get() || !_impl->session || ImGui::IsKeyPressed(ImGuiKey_Escape) ||
        right <= left || bottom <= top)
    {
        _impl->viewportIconSize = 0;
        _impl->captureWidget.cancelRegion();
        return;
    }
    const auto size = _impl->viewportIconSize;
    const auto region = _impl->captureWidget.drawRegion(left, top, right, bottom);
    if (!_impl->captureWidget.selectingRegion())
    {
        _impl->viewportIconSize = 0;
    }
    if (!region)
    {
        return;
    }

    _impl->viewportIconSize = 0;
    _impl->capturePending = true;
    const auto weak = std::weak_ptr(_impl);
    const auto session = _impl->session;
    const auto canceled = [weak]
    {
        if (const auto editor = weak.lock())
        {
            editor->capturePending = false;
            editor->propertyStatus = "The viewport capture was canceled";
        }
    };
    try
    {
        _impl->captureContext([weak, session, target, region = *region, size, canceled](auto& renderer, auto*, auto*)
        {
            const auto editor = weak.lock();
            if (!editor || editor->session != session || !target.get())
            {
                canceled();
                return;
            }
            try
            {
                auto& deferred = dynamic_cast<draw::RendererDeferred&>(renderer);
                deferred.requestSceneColorCapture();
                Impl::completeViewportCapture(editor, session, target, region, size,
                    std::chrono::steady_clock::now() + std::chrono::seconds(2), canceled);
            }
            catch (const std::exception& error)
            {
                editor->capturePending = false;
                editor->propertyStatus = error.what();
            }
        }, canceled);
    }
    catch (const std::exception& error)
    {
        _impl->capturePending = false;
        _impl->propertyStatus = error.what();
    }
}

void LibraryEditor::drawDialogs()
{
    _impl->metadata.draw();
    _impl->drawConfirmation();
    _impl->resources.draw();
}

}
