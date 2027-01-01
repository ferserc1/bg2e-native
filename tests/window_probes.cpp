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

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "draw/editor_tools/probe.hpp"
#include "draw/renderer_initialization/probe.hpp"
#include "draw/renderer_lifecycle/probe.hpp"
#include "draw/update_synchronization/probe.hpp"

#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/RenderQueue.hpp>
#include <bg2e/scene/UserInterfaceComponent.hpp>
#include <bg2e/manipulation/SelectableComponent.hpp>
#include <bg2e/manipulation/SelectionManager.hpp>
#include <bg2e/scene/UIInteractionComponent.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/gpu/Instance.hpp>
#include <bg2e/gpu/SurfaceFrame.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/gpu/Factory.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/ui/Button.hpp>
#include <bg2e/ui/Layout.hpp>
#include <bg2e/ui/Value.hpp>
#include <bg2e/ui/UserInterface.hpp>
#include "../lib/src/bg2e/ui/detail/TextureUserInterface.hpp"
#include <bg2e/physics/SimulationDelegate.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>

#include <array>
#include <cmath>
#include <vector>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace {
class CursorPlayer final : public bg2e::scene::PlayerControllerComponent {
public:
    void simulationStarted() override
    {
        if (isActivePlayer() && !setRelativeMouseMode(true))
        {
            throw std::runtime_error("Could not request relative input on startup");
        }
    }

    void mouseCaptureLost() noexcept override
    {
        ++losses;
    }

    unsigned losses = 0;
};

class PanelProbe final : public bg2e::scene::UserInterfaceComponent {
public:
    unsigned draws = 0;
    uint32_t buttonHeight = 0;

protected:
    void onDrawUI(bg2e::ui::LabelGenerator& label) override
    {
        ++draws;
        buttonHeight = bg2e::ui::Layout::calcButtonHeight("Power");
        UserInterfaceComponent::onDrawUI(label);
    }
};

bool checkScenePanel(bg2e::draw::Engine& engine, bg2e::ui::detail::TextureUserInterface& session)
{
    using namespace bg2e;
    auto node = std::make_shared<scene::Node>("Panel");
    auto panel = std::make_shared<PanelProbe>();
    node->addComponent(panel);
    panel->setPixelsPerUnit(500);
    panel->setUpdateDistance(0.1f);
    panel->loadResources(engine);
    if (!panel->renderable() || panel->prepareResources(engine))
    {
        return false;
    }
    const auto image = panel->drawMaterial(0)->albedoTexture()->imageResource();
    const auto submit = [&](float x)
    {
        draw::RenderQueue queue;
        queue.beginFrame(engine);
        queue.enqueue(*node, *panel, 0, glm::translate(glm::mat4(1), glm::vec3(x, 0, -0.5f)));
        engine.device()->immediateSubmit([&](gpu::CommandBuffer* command)
        {
            draw::FrameContext frame{engine, *command, *image, image->size()};
            session.recordScene(frame, queue, glm::mat4(1), glm::scale(glm::mat4(1), glm::vec3(1, 1, -1)));
        });
    };
    submit(0.19f);
    submit(0.19f);
    if (panel->draws != 1)
    {
        return false;
    }
    panel->setUpdateDistance(0.501f);
    submit(0.19f); // Closest point is in range even though the center is farther away.
    panel->setUpdateDistance(0);
    submit(2); // Outside the frustum.
    submit(0);
    const auto geometry = panel->geometry();
    const auto normalHeight = panel->buttonHeight;
    panel->setUiScale(10.0f);
    submit(0);
    if (!normalHeight || panel->buttonHeight <= 8 * normalHeight || panel->prepareResources(engine) ||
        panel->geometry() != geometry || panel->drawMaterial(0)->albedoTexture()->imageResource() != image)
    {
        return false;
    }
    panel->setPixelsPerUnit(1000);
    if (panel->draws != 4 || image->currentLayout() != gpu::ImageLayout::ShaderReadOnly ||
        !panel->prepareResources(engine) || panel->geometry() != geometry ||
        panel->drawMaterial(0)->albedoTexture()->imageResource()->size() != gpu::Size2D{400, 300})
    {
        return false;
    }

    auto selectable = std::make_shared<manipulation::SelectableComponent>();
    node->addComponent(selectable);
    manipulation::SelectionManager selection(&engine);
    if (!selection.addToSelectedItems(node.get()))
    {
        return false;
    }
    const auto id = selectable->identifier(0);
    panel->setWidth(0.25f);
    panel->setHeight(0.5f);
    if (!panel->prepareResources(engine) || panel->geometry() == geometry)
    {
        return false;
    }
    selection.refreshSelection();
    return selection.selectedNode() == node.get() && selectable->isSelected(0) && selectable->identifier(0) == id &&
        panel->drawMaterial(0)->albedoTexture()->imageResource()->size() == gpu::Size2D{250, 500};
}

class ButtonProbe final : public bg2e::scene::UserInterfaceComponent {
public:
    int clicks = 0;
    std::string text;

protected:
    void onDrawUI(bg2e::ui::LabelGenerator& label) override
    {
        if (clicks)
        {
            bg2e::ui::Value::text(label("Name"), text);
        }
        else if (bg2e::ui::Button::button(label("Power")))
        {
            ++clicks;
        }
    }
};

bool checkPanelInput(bg2e::draw::Engine& engine, bg2e::ui::UserInterface& overlay,
    bg2e::ui::detail::TextureUserInterface& session)
{
    using namespace bg2e;
    auto root = std::make_shared<scene::Node>("Domain");
    root->addComponent(new scene::PhysicsDomainComponent());
    root->physicsDomain()->setGravity(glm::vec3(0));
    const auto child = [](scene::Node& parent, const char* name, glm::vec3 position)
    {
        auto node = std::make_shared<scene::Node>(name);
        node->addComponent(scene::TransformComponent::makeTranslated(position));
        parent.addChild(node);
        return node;
    };
    auto zone = child(*root, "Station", {0, 1, 0});
    auto station = std::make_shared<scene::UIInteractionComponent>();
    zone->addComponent(station);
    auto player = child(*root, "Player", {0, 0, 0});
    player->addComponent(new scene::CharacterControllerComponent());
    player->addComponent(new scene::PlayerControllerComponent());
    player->addComponent(new scene::CameraComponent());
    player->camera()->setProjection(new math::PerspectiveProjection());
    auto capsule = std::make_shared<scene::ColliderComponent>();
    auto shape = capsule->settings();
    shape.kind = scene::ColliderComponent::Kind::Capsule;
    capsule->setSettings(shape);
    child(*player, "Capsule", {0, 1, 0})->addComponent(capsule);
    auto document = std::make_shared<scene::Scene>();
    document->setSceneRoot(root);
    document->setMainCamera(player->camera());

    auto farPanel = std::make_shared<ButtonProbe>();
    auto nearPanel = std::make_shared<ButtonProbe>();
    for (auto panel : {farPanel, nearPanel})
    {
        child(*root, "Panel", {0.16f, -0.12f, panel == farPanel ? -0.8f : -0.5f})->addComponent(panel);
        panel->setPixelsPerUnit(500);
        panel->loadResources(engine);
        if (!panel->renderable())
        {
            return false;
        }
    }
    physics::SimulationDelegate simulation;
    simulation.start(document);
    simulation.update(simulation.world(0).stepSeconds());
    simulation.update(station->transitionSeconds());
    if (scene::UIInteractionComponent::active(*document) != station || !station->acceptsPanelInput())
    {
        return false;
    }
    const auto seated = player->camera()->viewMatrix();
    if (std::abs(seated[3].y + 1.0f) > 0.001f)
    {
        return false;
    }
    station->setFreeLookKey(app::KeyEvent::KeyLeftShift);
    simulation.keyDown(app::KeyEvent::KeyLeftAlt);
    if (simulation.mouseInputCaptured())
    {
        return false;
    }
    simulation.keyDown(app::KeyEvent::KeyLeftShift);
    if (!simulation.mouseInputCaptured() || station->acceptsPanelInput())
    {
        return false;
    }
    simulation.relativeMouseMove(40, -20);
    const auto turned = player->camera()->viewMatrix();
    simulation.keyUp(app::KeyEvent::KeyLeftShift);
    simulation.relativeMouseMove(30, 20);
    simulation.update(simulation.world(0).stepSeconds());
    if (turned == seated || turned != player->camera()->viewMatrix() || simulation.mouseInputCaptured() ||
        !station->acceptsPanelInput())
    {
        return false;
    }

    struct ProbeFrame final : gpu::SurfaceFrame {
        gpu::Image* image = nullptr;

        gpu::Image* colorImage() const override
        {
            return image;
        }
        gpu::Image* depthImage() const override
        {
            return nullptr;
        }
        bool isValid() const override
        {
            return image && image->isValid();
        }
    } surface;
    surface.image = nearPanel->drawMaterial(0)->albedoTexture()->imageResource().get();
    const auto submit = [&](bool refresh)
    {
        draw::RenderQueue queue;
        queue.beginFrame(engine);
        for (auto panel : {farPanel, nearPanel})
        {
            auto* node = panel->ownerNode();
            queue.enqueue(*node, *panel, 0, node->worldMatrix());
        }
        engine.device()->immediateSubmit([&](gpu::CommandBuffer* command)
        {
            overlay.newFrame(*command, surface);
            if (refresh)
            {
                draw::FrameContext frame{engine, *command, *surface.image, surface.image->size()};
                session.recordScene(frame, queue, glm::mat4(1), glm::scale(glm::mat4(1), glm::vec3(1, 1, -1)));
            }
        });
    };
    submit(true);
    auto* window = engine.instance()->window();
    int width = 0, height = 0;
    SDL_GetWindowSize(window, &width, &height);
    SDL_Event motion{};
    motion.type = SDL_MOUSEMOTION;
    motion.motion.windowID = SDL_GetWindowID(window);
    motion.motion.x = width / 2;
    motion.motion.y = height / 2;
    const auto click = [&]()
    {
        SDL_Event button{};
        button.button.windowID = motion.motion.windowID;
        button.button.button = SDL_BUTTON_LEFT;
        overlay.processEvent(&motion);
        button.type = SDL_MOUSEBUTTONDOWN;
        overlay.processEvent(&button);
        submit(false);
        button.type = SDL_MOUSEBUTTONUP;
        overlay.processEvent(&button);
        submit(true);
        submit(true);
    };
    click();
    // Removing the first panel moves the second to a different atlas tile.
    farPanel->setUpdateDistance(0.1f);
    click();
    SDL_Event text{};
    text.type = SDL_TEXTINPUT;
    text.text.windowID = motion.motion.windowID;
    text.text.text[0] = 'a';
    overlay.processEvent(&text);
    submit(true);
    station->release();
    text.text.text[0] = 'b';
    overlay.processEvent(&text);
    submit(true);
    return nearPanel->clicks == 1 && nearPanel->text == "a" && farPanel->clicks == 0;
}

bool checkTexturePanels(bg2e::draw::Engine& engine)
{
    using namespace bg2e;
    using Session = ui::detail::TextureUserInterface;
    ui::UserInterface overlay;
    overlay.init(&engine);
    auto* active = Session::forEngine(engine);
    if (!active)
    {
        return false;
    }
    auto& session = *active;
    auto a = session.createTarget(1, {96, 96});
    auto b = session.createTarget(2, {96, 96});
    auto c = session.createTarget(3, {96, 96});
    auto d = session.createTarget(4, {96, 96});
    if (!a || !b || !c || !d)
    {
        return false;
    }
    const auto button = [](ui::LabelGenerator& label)
    {
        ui::Button::button(label("Power"));
    };
    const auto blank = [](ui::LabelGenerator&) {};
    std::array<Session::Panel, 4> panels{{
        {1, a.get(), button}, {2, b.get(), blank}, {3, c.get(), blank}, {4, d.get(), button}
    }};
    const auto render = [&](std::span<const Session::Panel> batch)
    {
        bool ok = false;
        engine.device()->immediateSubmit([&](gpu::CommandBuffer* command)
        {
            ok = session.record(*command, 1.0f / 60.0f, batch);
        });
        // The setter verifies the active context and skips unchanged preferences.
        ui::UserInterface::setToolbarConfiguration(ui::UserInterface::getToolbarConfiguration());
        return ok;
    };
    const auto pixels = [](gpu::Image& image)
    {
        std::vector<uint8_t> result;
        if (image.currentLayout() == gpu::ImageLayout::ShaderReadOnly)
        {
            image.readPixels(result, {});
        }
        return result;
    };
    if (!render(panels))
    {
        return false;
    }
    const auto filled = pixels(*a);
    const auto empty = pixels(*b);
    if (filled.empty() || empty.empty() || filled == empty || pixels(*c) != empty || pixels(*d) != filled)
    {
        return false;
    }
    // A scaled tile must not affect another tile in the same frame or the next frame.
    const float overlayScale = ui::UserInterface::getScale();
    panels[0].uiScale = 1.5f;
    if (!render(panels) || pixels(*a) == filled || pixels(*d) != filled ||
        ui::UserInterface::getScale() != overlayScale)
    {
        return false;
    }
    panels[0].uiScale = 1.0f;
    if (!render(panels) || pixels(*a) != filled)
    {
        return false;
    }
    panels[1].draw = button;
    return render(std::span(panels).subspan(1, 1)) && pixels(*b) == filled &&
        pixels(*a) == filled && pixels(*c) == empty && pixels(*d) == filled &&
        checkScenePanel(engine, session) && checkPanelInput(engine, overlay, session);
}

void checkSimulationCursor()
{
    using namespace bg2e;
    auto root = std::make_shared<scene::Node>("Cursor probe");
    root->addComponent(new scene::CameraComponent());
    root->camera()->setProjection(new math::PerspectiveProjection());
    auto player = std::make_shared<CursorPlayer>();
    root->addComponent(player);
    auto document = std::make_shared<scene::Scene>();
    document->setSceneRoot(root);
    physics::SimulationDelegate simulation;
    simulation.setShortcuts({.stop = {.key = app::KeyEvent::KeyEscape},
        .releaseCursor = {.key = app::KeyEvent::KeyEscape, .cmdOrCtrlModifier = true}});
    simulation.start(document);
    if (!simulation.mouseInputCaptured())
    {
        throw std::runtime_error("Component startup capture was lost");
    }
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_ESCAPE;
#if defined(__APPLE__)
    event.key.keysym.mod = KMOD_LGUI;
#else
    event.key.keysym.mod = KMOD_LCTRL;
#endif
    simulation.keyDown(app::KeyEvent::fromSDLEvent(event));
    if (simulation.mouseInputCaptured() || !simulation.captureSuspended() || player->losses != 1)
    {
        throw std::runtime_error("The modified key press failed to suspend capture");
    }
    event.type = SDL_KEYUP;
    event.key.keysym.mod = KMOD_NONE;
    simulation.keyUp(app::KeyEvent::fromSDLEvent(event));
    simulation.mouseButtonDown(0, 0, 0);
    if (!simulation.isRunning() || simulation.mouseInputCaptured() ||
        !simulation.releaseIfNeeded() || !simulation.restoreCapture() || !simulation.mouseInputCaptured())
    {
        throw std::runtime_error("Only the application should restore suspended capture");
    }
    if (!simulation.releaseIfNeeded() || !player->setRelativeMouseMode(false) ||
        !simulation.restoreCapture() || simulation.mouseInputCaptured())
    {
        throw std::runtime_error("An explicit component release must supersede a pending restore");
    }
    if (!player->setRelativeMouseMode(true) || !simulation.releaseIfNeeded() ||
        !player->setRelativeMouseMode(true) || simulation.captureSuspended() || !simulation.mouseInputCaptured())
    {
        throw std::runtime_error("The latest component capture must supersede the application override");
    }
    if (!simulation.releaseIfNeeded() || !app::InputDelegate::setRelativeMouseMode(false) ||
        simulation.captureSuspended() || !simulation.restoreCapture() || simulation.mouseInputCaptured())
    {
        throw std::runtime_error("A low-level release must cancel pending restoration");
    }
    if (!simulation.captureCursor())
    {
        throw std::runtime_error("Failed to recapture before stopping");
    }
    simulation.stop();
    if (simulation.mouseInputCaptured() || simulation.captureSuspended())
    {
        throw std::runtime_error("Stopping simulation retained mouse capture");
    }
}
}

int main(int argc, char** argv)
{
    if (argc != 4)
    {
        std::cerr << "Usage: test_window_probes PROBE BACKEND SHADERS\n";
        return 2;
    }
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::cout << "BG2E_CTEST_SKIP: " << SDL_GetError() << '\n';
        return 0;
    }
    struct SdlSession {
        ~SdlSession() { SDL_Quit(); }
    } session;
    using namespace bg2e;
    try
    {
        draw::EngineConfig config;
        const bool metal = std::string_view(argv[2]) == "metal";
        config.backend = metal ? gpu::BackendType::Metal : gpu::BackendType::Vulkan;
        config.applicationName = "bg2e CTest window probe";
        const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
            SDL_CreateWindow("bg2e CTest", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                480, 320, metal ? SDL_WINDOW_METAL : SDL_WINDOW_VULKAN), SDL_DestroyWindow);
        if (!window)
        {
            throw std::runtime_error(SDL_GetError());
        }
        auto backend = gpu::Factory::acquireBackend(config.backend);
        draw::Engine engine;
        engine.init(window.get(), *backend, config);
        try
        {
            const std::string_view probe(argv[1]);
            if (probe == "draw_renderer_initialization")
            {
                draw::tests::runInitializationPreferencesProbe(engine);
                if (!checkTexturePanels(engine))
                {
                    std::cerr << "Shared UI texture rendering or panel isolation failed.\n";
                    engine.cleanup();
                    return 1;
                }
            }
            else if (probe == "draw_renderer_lifecycle")
            {
                draw::tests::runRendererLifecycleProbe(engine);
            }
            else if (probe == "draw_editor_tools")
            {
                checkSimulationCursor();
                auto delegate = std::make_shared<model_edit::AppDelegate>();
                draw::RenderLoop loop;
                loop.setDelegate(delegate);
                loop.init(&engine);
                loop.initScene();
                loop.frame(1.0f / 60.0f);
                model_edit::tests::runEditorToolsProbe(delegate, engine);
                loop.cleanup();
            }
            else if (probe == "draw_update_synchronization")
            {
                draw::RendererConfiguration configuration;
                configuration.upscaler = std::make_shared<draw::ResamplingUpscaler>();
                auto delegate = std::make_shared<draw::DefaultRenderLoopDelegate>(
                    std::make_unique<draw::RendererDeferred>(std::filesystem::path(argv[3])), configuration);
                draw::RenderLoop loop;
                loop.setDelegate(delegate);
                loop.init(&engine);
                loop.initScene();
                loop.frame(1.0f / 60.0f);
                const bool passed = draw::tests::runUpdateSynchronizationProbe(*delegate);
                loop.cleanup();
                if (!passed)
                {
                    throw std::runtime_error("Renderer synchronization probe failed");
                }
            }
            else
            {
                throw std::invalid_argument("Unknown window probe");
            }
        }
        catch (...)
        {
            engine.cleanup();
            throw;
        }
        engine.cleanup();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
