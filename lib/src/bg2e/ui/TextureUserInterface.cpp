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

#include <bg2e/base/PlatformTools.hpp>
#include "detail/TextureUserInterface.hpp"
#include "detail/ImGuiBackend.hpp"
#include "detail/PanelPicking.hpp"
#include <bg2e/scene/UIInteractionComponent.hpp>
#include <bg2e/ui/ModalDialog.hpp>
#include "../gpu/GuiAtlas.hpp"
#include <bg2e/draw/RenderQueue.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/UserInterfaceComponent.hpp>
#include <bg2e/gpu/CleanupManager.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/gpu/SurfaceFrame.hpp>
#include <bg2e/gpu/WindowSurface.hpp>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cfloat>
#include <deque>
#include <iostream>
#include <iterator>
#include <optional>
#include <unordered_set>
#include <vector>

namespace bg2e::ui::detail {
namespace {

// The four corners form a parallelogram even under scaled, rotated ancestors.
using Corners = std::array<glm::dvec3, 4>;

bool outsideFrustum(const Corners& corners, const glm::dmat4& viewProjection)
{
    unsigned common = 63;
    for (const auto& corner : corners)
    {
        const auto p = viewProjection * glm::dvec4(corner, 1);
        // Right-handed clip space with a zero-to-one depth range.
        common &= (p.x < -p.w ? 1u : 0u) | (p.x > p.w ? 2u : 0u) |
            (p.y < -p.w ? 4u : 0u) | (p.y > p.w ? 8u : 0u) |
            (p.z < 0 ? 16u : 0u) | (p.z > p.w ? 32u : 0u);
    }
    return common != 0;
}

bool withinDistance(const Corners& corners, const glm::dvec3& camera, double distance)
{
    if (distance == 0)
    {
        return true;
    }
    const auto normal = glm::cross(corners[1] - corners[0], corners[3] - corners[0]);
    const double limit = distance * distance;
    const auto height = glm::dot(normal, camera - corners[0]);
    if (height * height > limit * glm::dot(normal, normal))
    {
        return false;
    }
    // The projected camera is either inside the panel or closest to an edge.
    bool inside = true;
    for (size_t i = 0; i < corners.size(); ++i)
    {
        const auto edge = corners[(i + 1) % corners.size()] - corners[i];
        const auto delta = camera - corners[i];
        const double lengthSquared = glm::dot(edge, edge);
        if (lengthSquared == 0)
        {
            return false;
        }
        const auto offset = delta - edge * std::clamp(glm::dot(delta, edge) / lengthSquared, 0.0, 1.0);
        if (glm::dot(offset, offset) <= limit)
        {
            return true;
        }
        inside = inside && glm::dot(glm::cross(edge, delta), normal) >= 0;
    }
    return inside;
}

struct RestoreContext {
    ImGuiContext* previous = ImGui::GetCurrentContext();

    ~RestoreContext()
    {
        ImGui::SetCurrentContext(previous);
    }
};

// Only the real presentation frame participates in queue submission.
struct AtlasFrame final : gpu::SurfaceFrame {
    std::shared_ptr<gpu::Image> image;

    gpu::Image* colorImage() const override
    {
        return image.get();
    }
    gpu::Image* depthImage() const override
    {
        return nullptr;
    }
    bool isValid() const override
    {
        return image && image->isValid();
    }
};

// Keep button/key transitions across presentations where the scene did not
// refresh. Positions stay in logical window coordinates until the next draw.
struct InputSample {
    glm::dvec2 cursor{-1};
    glm::dvec2 extent{0};
    std::vector<ImGuiInputEvent> events;
};

struct Tile {
    const TextureUserInterface::Panel* panel;
    uint32_t x = 0;
    uint32_t y = 0;
    bool ready = false;
    int firstWindow = 0;
};

gpu::Size2D pack(std::vector<Tile>& tiles, uint32_t limit)
{
    uint64_t area = 0;
    uint32_t widest = 0;
    for (const auto& tile : tiles)
    {
        const auto size = tile.panel->target->size();
        area += uint64_t(size.width) * size.height;
        widest = std::max(widest, size.width);
    }
    if (area > uint64_t(limit) * limit)
    {
        return {};
    }
    std::stable_sort(tiles.begin(), tiles.end(), [](const Tile& a, const Tile& b)
    {
        return a.panel->target->height() > b.panel->target->height();
    });
    // Start near square and widen the shelves if the last row exceeds the device limit.
    auto width = std::max(widest, uint32_t(std::ceil(std::sqrt(double(area)))));
    for (;;)
    {
        gpu::Size2D extent;
        uint32_t x = 0;
        uint32_t y = 0;
        for (auto& tile : tiles)
        {
            const auto size = tile.panel->target->size();
            if (size.width > width - x)
            {
                x = 0;
                y = extent.height;
            }
            tile.x = x;
            tile.y = y;
            x += size.width;
            extent.width = std::max(extent.width, x);
            extent.height = std::max(extent.height, y + size.height);
            if (extent.height > limit)
            {
                break;
            }
        }
        if (extent.height <= limit)
        {
            return extent;
        }
        if (width == limit)
        {
            return {};
        }
        width = std::min(limit, width * 2);
    }
}

struct WindowPlacement {
    uint64_t panel = 0;
    ImVec2 origin;
};

// Child windows, popups and tooltips can extend beyond their parent. Restrict
// their GPU scissors to the tile of the callback that opened them.
void clipWindows(ImGuiContext& context, const std::vector<Tile>& tiles, std::vector<WindowPlacement>& placements)
{
    placements.assign(context.WindowsActiveCount, WindowPlacement{});
    for (auto* window : context.Windows)
    {
        if (!window->Active || window->BeginOrderWithinContext < tiles.front().firstWindow ||
            window->BeginOrderWithinContext >= context.WindowsActiveCount)
        {
            continue;
        }
        const auto next = std::upper_bound(tiles.begin(), tiles.end(), window->BeginOrderWithinContext,
            [](int order, const Tile& tile)
            {
                return order < tile.firstWindow;
            });
        const auto& tile = *std::prev(next);
        placements[window->BeginOrderWithinContext] = {tile.panel->id, {float(tile.x), float(tile.y)}};
        // ImGui uses last frame's rectangles for hit testing, including popups.
        window->OuterRectClipped.ClipWith(ImRect(float(tile.x), float(tile.y),
            float(tile.x + tile.panel->target->width()), float(tile.y + tile.panel->target->height())));
        for (auto& command : window->DrawList->CmdBuffer)
        {
            auto& clip = command.ClipRect;
            clip.x = std::max(clip.x, float(tile.x));
            clip.y = std::max(clip.y, float(tile.y));
            clip.z = std::min(clip.z, float(tile.x + tile.panel->target->width()));
            clip.w = std::min(clip.w, float(tile.y + tile.panel->target->height()));
        }
    }
}

// Begin reads window padding, so apply the panel style before opening the
// window. Restore the exact style instead of inversely scaling rounded sizes.
struct PanelStyle {
    ImGuiStyle saved = ImGui::GetStyle();

    explicit PanelStyle(float scale)
    {
        auto& style = ImGui::GetStyle();
        // Keep spacing proportional when ImGui reaches its font baking limit.
        scale = std::min(scale, IMGUI_FONT_SIZE_MAX / saved.FontSizeBase);
        style.ScaleAllSizes(scale);
        style.WindowMinSize = saved.WindowMinSize;
        ImGui::PushFont(nullptr, saved.FontSizeBase * scale);
    }

    ~PanelStyle()
    {
        ImGui::PopFont();
        ImGui::GetStyle() = saved;
    }
};

bool drawPanel(const Tile& tile)
{
    const auto& panel = *tile.panel;
    const auto name = "ui_" + std::to_string(panel.id);
    LabelGenerator label(name);
    std::optional<PanelStyle> style;
    if (panel.uiScale != 1.0f)
    {
        style.emplace(panel.uiScale);
    }
    ImGui::SetNextWindowPos({float(tile.x), float(tile.y)});
    ImGui::SetNextWindowSize({float(panel.target->width()), float(panel.target->height())});
    ImGui::SetNextWindowBgAlpha(1.0f);
    constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoScrollWithMouse;
    const bool visible = ImGui::Begin(name.c_str(), nullptr, flags);
    bool drawn = false;
    if (visible)
    {
        ImGuiErrorRecoveryState saved;
        ImGui::ErrorRecoveryStoreState(&saved);
        try
        {
            panel.draw(label);
            drawn = true;
        }
        catch (...)
        {
            std::cerr << "UI callback failed for " << name << ", retaining its previous texture.\n";
            auto& io = ImGui::GetIO();
            const auto assertOnError = io.ConfigErrorRecoveryEnableAssert;
            io.ConfigErrorRecoveryEnableAssert = false;
            ImGui::ErrorRecoveryTryToRecoverState(&saved);
            io.ConfigErrorRecoveryEnableAssert = assertOnError;
        }
    }
    ImGui::End();
    return drawn;
}

}

struct TextureUserInterface::Impl {
    draw::Engine& engine;
    ImGuiContext* context = nullptr;
    std::unique_ptr<ImGuiBackend> backend;
    AtlasFrame atlas;
    std::atomic_bool hasTargets{false};

    std::weak_ptr<scene::UIInteractionComponent> station;
    std::deque<InputSample> samples;
    std::vector<WindowPlacement> placements;
    PanelHit hit;
    bool interacting = false;

    void resetInput()
    {
        station.reset();
        samples.clear();
        hit = {};
        if (context && interacting)
        {
            RestoreContext restore;
            ImGui::SetCurrentContext(context);
            auto& io = ImGui::GetIO();
            io.ClearEventsQueue();
            io.ClearInputMouse();
            io.ClearInputKeys();
            ImGui::ClearActiveID();
            ImGui::SetWindowFocus(nullptr);
            if (!context->OpenPopupStack.empty())
            {
                ImGui::ClosePopupToLevel(0, false);
            }
        }
        interacting = false;
    }

    void feedInput(const std::vector<Tile>& tiles)
    {
        if (samples.empty())
        {
            return;
        }
        interacting = true;
        auto& io = ImGui::GetIO();
        ImVec2 position(-FLT_MAX, -FLT_MAX);
        for (const auto& tile : tiles)
        {
            if (tile.panel->id == hit.id)
            {
                // NewFrame tests last frame's windows before Begin moves them.
                // Repacking can put an unrelated panel at the previous coordinates.
                for (auto* window : context->Windows)
                {
                    const auto order = size_t(window->BeginOrderWithinContext);
                    if (!window->Active || order >= placements.size())
                    {
                        continue;
                    }
                    const auto& previous = placements[order];
                    if (previous.panel == hit.id)
                    {
                        window->OuterRectClipped.Translate({float(tile.x) - previous.origin.x,
                            float(tile.y) - previous.origin.y});
                    }
                    else
                    {
                        window->OuterRectClipped = ImRect(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
                    }
                }
                const auto size = tile.panel->target->size();
                position = {float(tile.x + std::floor(hit.uv.x * size.width)),
                            float(tile.y + std::floor(hit.uv.y * size.height))};
                break;
            }
        }
        io.AddMousePosEvent(position.x, position.y);
        for (const auto& event : samples.front().events)
        {
            switch (event.Type)
            {
            case ImGuiInputEventType_MouseButton:
                io.AddMouseButtonEvent(event.MouseButton.Button, event.MouseButton.Down);
                break;
            case ImGuiInputEventType_MouseWheel:
                io.AddMouseWheelEvent(event.MouseWheel.WheelX, event.MouseWheel.WheelY);
                break;
            case ImGuiInputEventType_Key:
            {
                // The window backend has already applied the macOS Ctrl/Cmd swap.
                const bool mac = io.ConfigMacOSXBehaviors;
                io.ConfigMacOSXBehaviors = false;
                io.AddKeyAnalogEvent(event.Key.Key, event.Key.Down, event.Key.AnalogValue);
                io.ConfigMacOSXBehaviors = mac;
                break;
            }
            case ImGuiInputEventType_Text:
                io.AddInputCharacter(event.Text.Char);
                break;
            default:
                break;
            }
        }
        samples.pop_front();
    }

    explicit Impl(draw::Engine& owner) : engine(owner)
    {
    }

    bool initialize()
    {
        if (context)
        {
            ImGui::SetCurrentContext(context);
            return true;
        }
        if (engine.backendType() == gpu::BackendType::Vulkan)
        {
            backend = createVulkanImGuiBackend();
        }
#ifdef BG2E_IS_MAC
        else if (engine.backendType() == gpu::BackendType::Metal)
        {
            backend = createMetalImGuiBackend();
        }
#endif
        if (!backend)
        {
            return false;
        }
        context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        auto& io = ImGui::GetIO();
        // Input has already been split into frames by the window context.
        io.ConfigInputTrickleEventQueue = false;
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        auto& style = ImGui::GetStyle();
        style.WindowMinSize = {1, 1};
        style.WindowRounding = 0;
        style.WindowBorderSize = 0;
        try
        {
            backend->initialize(engine);
            return true;
        }
        catch (const std::exception& error)
        {
            std::cerr << "Cannot initialize texture UI: " << error.what() << '\n';
            shutdown();
            return false;
        }
    }

    void shutdown()
    {
        if (context)
        {
            ImGui::SetCurrentContext(context);
            backend->shutdown();
            backend.reset();
            ImGui::DestroyContext(context);
            context = nullptr;
        }
    }

    std::shared_ptr<gpu::Image> allocate(gpu::Size2D size, gpu::ImageUsage usage, const std::string& name)
    {
        auto* device = engine.device();
        auto* surface = engine.surface();
        if (!device || !surface || size.isZero())
        {
            return {};
        }
        const auto limit = device->renderingCapabilities().maxImageDimension2D;
        const auto format = surface->colorFormat();
        if (size.width > limit || size.height > limit || !device->formatCapabilities(format).supports(usage))
        {
            std::cerr << "Unsupported UI texture size or format for " << name << '\n';
            return {};
        }
        gpu::ImageDescription description;
        description.size = size;
        description.usage = usage;
        description.format = format;
        description.debugName = name;
        try
        {
            return device->createImage(description);
        }
        catch (const std::exception& error)
        {
            std::cerr << "Cannot create " << name << ": " << error.what() << '\n';
            return {};
        }
    }

    bool prepareAtlas(gpu::Size2D size)
    {
        if (atlas.isValid() && atlas.image->pixelFormat() == engine.surface()->colorFormat() &&
            atlas.image->width() >= size.width && atlas.image->height() >= size.height)
        {
            return true;
        }
        auto image = allocate(size, gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::TransferSrc,
            "ui-panel-render-atlas");
        if (!image || !image->isValid())
        {
            return false;
        }
        if (atlas.image)
        {
            engine.cleanupManager().defer([previous = atlas.image]() {});
        }
        atlas.image = std::move(image);
        return true;
    }
};

TextureUserInterface::TextureUserInterface(draw::Engine& engine)
    : _impl(std::make_unique<Impl>(engine))
{
}

TextureUserInterface::~TextureUserInterface()
{
    RestoreContext restore;
    _impl->shutdown();
}

std::shared_ptr<gpu::Image> TextureUserInterface::createTarget(uint64_t id, gpu::Size2D size) const
{
    _impl->hasTargets = true;
    return _impl->allocate(size, gpu::ImageUsage::ColorAttachment | gpu::ImageUsage::TransferDst | gpu::ImageUsage::Sampled |
        gpu::ImageUsage::TransferSrc, "ui-panel-" + std::to_string(id) + "-texture");
}

void TextureUserInterface::captureInput()
{
    auto station = _impl->station.lock();
    if (!station && !_impl->interacting)
    {
        return;
    }
    auto* owner = station ? station->scene() : nullptr;
    auto& io = ImGui::GetIO();
    if (!owner || !station->acceptsPanelInput() || scene::UIInteractionComponent::active(*owner) != station ||
        ModalDialog::blocksInput() || io.AppFocusLost || io.WantCaptureKeyboard)
    {
        _impl->resetInput();
        return;
    }

    InputSample sample;
    sample.extent = {io.DisplaySize.x, io.DisplaySize.y};
    if (!io.WantCaptureMouse)
    {
        sample.cursor = {io.MousePos.x + 0.5, io.MousePos.y + 0.5};
    }
    for (const auto& event : ImGui::GetCurrentContext()->InputEventsTrail)
    {
        if ((event.Type == ImGuiInputEventType_Key && event.Key.Key != ImGuiKey_Escape) ||
            event.Type == ImGuiInputEventType_Text ||
            (event.Type == ImGuiInputEventType_MouseButton && (!io.WantCaptureMouse || !event.MouseButton.Down)) ||
            (event.Type == ImGuiInputEventType_MouseWheel && !io.WantCaptureMouse))
        {
            sample.events.push_back(event);
        }
    }
    auto& pending = _impl->samples;
    if (!pending.empty() && pending.back().events.empty())
    {
        pending.pop_back();
    }
    // A long pause should not replay an unbounded stream of stale gestures.
    if (pending.size() >= 32)
    {
        _impl->resetInput();
        return;
    }
    pending.push_back(std::move(sample));
}

void TextureUserInterface::recordScene(const draw::FrameContext& frame, const draw::RenderQueue& queue,
    const glm::mat4& view, const glm::mat4& projection)
{
    if (!_impl->hasTargets)
    {
        return;
    }
    const auto determinant = glm::determinant(view);
    if (queue.items().empty() || !std::isfinite(determinant) || determinant == 0)
    {
        _impl->resetInput();
        return;
    }
    const auto camera = glm::dvec3(glm::inverse(glm::dmat4(view))[3]);
    const auto viewProjection = glm::dmat4(projection) * glm::dmat4(view);
    std::shared_ptr<scene::UIInteractionComponent> station;
    std::optional<geobuild::ViewportRay> ray;
    _impl->hit = {};
    std::vector<Panel> batch;
    std::vector<std::shared_ptr<scene::UserInterfaceComponent>> owners;
    for (const auto& item : queue.items())
    {
        if (item.submeshIndex != 0)
        {
            continue;
        }
        auto node = item.node.lock();
        auto* panel = node ? dynamic_cast<scene::UserInterfaceComponent*>(node->drawableRender()) : nullptr;
        if (!panel || !panel->_target || panel->_target.get() != item.textureImages[0])
        {
            continue;
        }
        const auto world = glm::dmat4(item.worldMatrix);
        const auto center = glm::dvec3(world[3]);
        const auto x = glm::dvec3(world[0]) * (panel->_loadedSize.x * 0.5);
        const auto y = glm::dvec3(world[1]) * (panel->_loadedSize.y * 0.5);
        const Corners corners{center - x - y, center + x - y, center + x + y, center - x + y};
        if (outsideFrustum(corners, viewProjection))
        {
            continue;
        }
        const bool inRange = withinDistance(corners, camera, panel->updateDistance());
        if (!inRange && panel->_painted)
        {
            continue;
        }
        // An initial paint outside the update range does not enable input.
        if (auto* owner = node->scene(); inRange && owner)
        {
            auto current = scene::UIInteractionComponent::active(*owner);
            if (current && current->acceptsPanelInput() && !station)
            {
                station = current;
                if (_impl->station.lock() == station && !_impl->samples.empty())
                {
                    const auto& input = _impl->samples.front();
                    ray = geobuild::buildViewportRay({.cursor = input.cursor, .viewportSize = input.extent,
                        .view = glm::dmat4(view), .projection = glm::dmat4(projection)});
                }
            }
            if (ray && current == station)
            {
                pickPanel(_impl->hit, *ray, viewProjection, panel->_id, center, x, y);
            }
        }
        // Keep plugin instances alive even when a sibling callback edits the scene.
        owners.push_back(std::static_pointer_cast<scene::UserInterfaceComponent>(panel->shared_from_this()));
        batch.push_back({panel->_id, panel->_target.get(), [panel](LabelGenerator& label)
        {
            panel->onDrawUI(label);
        }, panel->uiScale()});
    }
    if (!station || _impl->station.lock() != station)
    {
        _impl->resetInput();
        _impl->station = station;
    }
    if (record(frame.commandBuffer, frame.sceneDeltaSeconds, batch))
    {
        for (auto& owner : owners)
        {
            owner->_painted = true;
        }
    }
}

bool TextureUserInterface::record(gpu::CommandBuffer& command, float delta, std::span<const Panel> panels)
{
    if (panels.empty())
    {
        return true;
    }
    auto& engine = _impl->engine;
    if (!command.isValid() || command.hasActiveScope() || !engine.device() || !engine.surface() || !engine.surface()->isValid())
    {
        return false;
    }
    const auto limit = engine.device()->renderingCapabilities().maxImageDimension2D;
    std::vector<Tile> tiles;
    std::unordered_set<uint64_t> ids;
    std::unordered_set<gpu::Image*> targets;
    for (const auto& panel : panels)
    {
        const auto* image = panel.target;
        const auto required = gpu::ImageUsage::Sampled | gpu::ImageUsage::TransferDst;
        if (!std::isfinite(panel.uiScale) || panel.uiScale <= 0 ||
            !panel.draw || !image || !image->isValid() || image->device() != engine.device() ||
            image->pixelFormat() != engine.surface()->colorFormat() || image->isCubemap() ||
            image->mipLevels() != 1 || image->size().isZero() || image->width() > limit || image->height() > limit ||
            (image->usage() & required) != required || !ids.insert(panel.id).second || !targets.insert(panel.target).second)
        {
            std::cerr << "Invalid or duplicate texture UI panel " << panel.id << '\n';
            continue;
        }
        tiles.push_back({&panel});
    }
    if (tiles.empty())
    {
        return false;
    }
    const auto size = pack(tiles, limit);
    if (size.isZero() || !_impl->prepareAtlas(size))
    {
        std::cerr << "Cannot fit UI panels into the render atlas.\n";
        return false;
    }
    RestoreContext restore;
    if (!_impl->initialize())
    {
        return false;
    }
    auto& atlas = _impl->atlas;
    _impl->backend->prepareFrame(&command, &atlas);
    auto& io = ImGui::GetIO();
    io.DisplaySize = {float(size.width), float(size.height)};
    io.DeltaTime = std::isfinite(delta) && delta > 0 ? delta : 1.0f / 60.0f;
    _impl->feedInput(tiles);
    ImGui::NewFrame();
    for (auto& tile : tiles)
    {
        tile.firstWindow = _impl->context->WindowsActiveCount;
        tile.ready = drawPanel(tile);
    }
    ImGui::Render();
    clipWindows(*_impl->context, tiles, _impl->placements);

    // A single backend draw advances the Vulkan upload ring once per submission.
    auto* source = atlas.colorImage();
    command.transition(source, gpu::ImageLayout::ColorAttachment);
    command.beginRendering(source);
    command.clearColor(0, {0, 0, 0, 1});
    command.endRendering();
    command.transition(source, gpu::ImageLayout::ColorAttachment);
    _impl->backend->draw(command, atlas);
    command.transition(source, gpu::ImageLayout::TransferSrc);

    auto copy = gpu::vk::GuiAtlasCopy::record;
#ifdef BG2E_IS_MAC
    if (engine.backendType() == gpu::BackendType::Metal)
    {
        copy = gpu::metal::GuiAtlasCopy::record;
    }
#endif
    bool complete = tiles.size() == panels.size();
    for (const auto& tile : tiles)
    {
        if (!tile.ready)
        {
            complete = false;
            continue;
        }
        auto* image = tile.panel->target;
        command.transition(image, gpu::ImageLayout::TransferDst);
        if (!copy(command, *source, *image, tile.x, tile.y))
        {
            std::cerr << "UI texture copy failed for panel " << tile.panel->id << '\n';
            complete = false;
        }
        command.transition(image, gpu::ImageLayout::ShaderReadOnly);
    }
    return complete;
}

}
