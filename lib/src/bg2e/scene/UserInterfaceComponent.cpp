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

#include <bg2e/scene/UserInterfaceComponent.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/reflection/Registration.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/gpu/WindowSurface.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/ui/Button.hpp>
#include <bg2e/ui/Layout.hpp>
#include <bg2e/ui/Text.hpp>
#include "../ui/detail/TextureUserInterface.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <iostream>
#include <limits>

namespace bg2e::scene {
namespace {

std::atomic<uint64_t> nextPanelId{1};

glm::uvec2 resolution(float width, float height, float density)
{
    const auto pixels = [density](float extent) -> uint32_t
    {
        const double value = std::round(double(extent) * density);
        if (!std::isfinite(value) || value < 1 || value > std::numeric_limits<uint32_t>::max())
        {
            return 0;
        }
        return uint32_t(value);
    };
    return {pixels(width), pixels(height)};
}

reflection::TypeRegistration<UserInterfaceComponent> registration([](auto& type)
{
    type.displayName("User Interface");
    UserInterfaceComponent::registerProperties(type);
});

}

UserInterfaceComponent::UserInterfaceComponent()
    : _id(nextPanelId++), _drawable(makeDrawable())
{
}

UserInterfaceComponent::UserInterfaceComponent(const UserInterfaceComponent& other)
    : _width(other._width), _height(other._height), _pixelsPerUnit(other._pixelsPerUnit),
      _uiScale(other._uiScale), _updateDistance(other._updateDistance),
      _id(nextPanelId++), _drawable(makeDrawable())
{
    _priority = other._priority;
    _ignoreSerialization = other._ignoreSerialization;
}

std::shared_ptr<Component> UserInterfaceComponent::clone() const
{
    return std::shared_ptr<UserInterfaceComponent>(new UserInterfaceComponent(*this));
}

glm::uvec2 UserInterfaceComponent::textureSize() const
{
    return resolution(_width, _height, _pixelsPerUnit);
}

void UserInterfaceComponent::setDimensions(float width, float height, float density)
{
    const auto size = resolution(width, height, density);
    if (!(width > 0 && height > 0 && density > 0) || !size.x || !size.y)
    {
        std::cerr << "Invalid UI panel dimensions or pixel density, keeping the previous values.\n";
        return;
    }
    const bool resize = width != _width || height != _height;
    _width = width;
    _height = height;
    _pixelsPerUnit = density;
    if (resize && !resourcesLoaded())
    {
        _drawable = makeDrawable();
    }
}

void UserInterfaceComponent::setWidth(float value)
{
    setDimensions(value, _height, _pixelsPerUnit);
}

void UserInterfaceComponent::setHeight(float value)
{
    setDimensions(_width, value, _pixelsPerUnit);
}

void UserInterfaceComponent::setPixelsPerUnit(float value)
{
    setDimensions(_width, _height, value);
}

void UserInterfaceComponent::setUiScale(float value)
{
    if (!std::isfinite(value) || value < minUiScale)
    {
        std::cerr << "UI scale must be finite and at least " << minUiScale << '\n';
        return;
    }
    _uiScale = value;
}

void UserInterfaceComponent::setUpdateDistance(float value)
{
    if (!std::isfinite(value) || value < 0)
    {
        std::cerr << "UI update distance must be finite and nonnegative.\n";
        return;
    }
    _updateDistance = value;
}

std::optional<ComponentIssue> UserInterfaceComponent::checkCompatibility(const Component& other) const
{
    const auto* render = dynamic_cast<const DrawableRenderComponent*>(&other);
    if (render && render != this && render->isSceneGeometry())
    {
        return ComponentIssue{"ui.drawable.overlap", ComponentIssueSeverity::Warning,
            "Only one drawable can render on this node.", "Move the UI panel to a separate node.", {}};
    }
    return std::nullopt;
}

std::shared_ptr<draw::Drawable> UserInterfaceComponent::makeDrawable() const
{
    auto mesh = std::make_shared<draw::Drawable::Mesh>();
    const float x = _width * 0.5f;
    const float y = _height * 0.5f;
    const glm::vec3 normal{0, 0, 1}, tangent{1, 0, 0};
    mesh->vertices = {
        {{-x, y, 0}, normal, {0, 0}, {0, 0}, tangent},
        {{x, y, 0}, normal, {1, 0}, {1, 0}, tangent},
        {{x, -y, 0}, normal, {1, 1}, {1, 1}, tangent},
        {{-x, -y, 0}, normal, {0, 1}, {0, 1}, tangent}};
    mesh->indices = {0, 2, 1, 0, 3, 2};
    mesh->submeshes = {{0, 6}};
    auto result = std::make_shared<draw::Drawable>();
    result->setMesh(mesh);
    result->setName("ui-panel-" + std::to_string(_id));
    result->setSubmeshName("Screen");
    result->materialDefinition().setLightEmission(1.0f);
    return result;
}

std::shared_ptr<const draw::Drawable> UserInterfaceComponent::drawable() const
{
    return _drawable;
}

bool UserInterfaceComponent::renderable(bool) const
{
    return _target && resourcesLoaded();
}

void UserInterfaceComponent::loadResources(draw::Engine& engine, SceneLoadProgress*)
{
    prepareResources(engine);
}

void UserInterfaceComponent::releaseResources()
{
    _drawable = makeDrawable();
    _target.reset();
    _loadedSize = glm::vec2(0);
    _painted = false;
}

bool UserInterfaceComponent::prepareResources(draw::Engine& engine)
try
{
    auto* session = ui::detail::TextureUserInterface::forEngine(engine);
    if (!session)
    {
        return false;
    }
    const auto pixels = textureSize();
    const glm::vec2 physical{_width, _height};
    const bool loaded = resourcesLoaded() && drawEngine() == &engine;
    const bool rebuild = !loaded || physical != _loadedSize;
    const bool replace = !loaded || !_target || _target->size() != gpu::Size2D{pixels.x, pixels.y} ||
        _target->pixelFormat() != engine.surface()->colorFormat();
    if (!replace && !rebuild)
    {
        return false;
    }

    auto target = _target;
    if (replace)
    {
        target = session->createTarget(_id, {pixels.x, pixels.y});
        if (!target || !target->isValid())
        {
            return false;
        }
        // Queue extraction validates every image before the first panel pass.
        engine.device()->immediateSubmit([&](gpu::CommandBuffer* command)
        {
            command->transition(target.get(), gpu::ImageLayout::ColorAttachment);
            command->beginRendering(target.get());
            command->clearColor(0, {0, 0, 0, 1});
            command->endRendering();
            command->transition(target.get(), gpu::ImageLayout::ShaderReadOnly);
        });
    }
    auto candidate = rebuild ? makeDrawable() : _drawable;
    if (rebuild)
    {
        candidate->load(&engine);
    }
    auto settings = std::make_shared<base::Texture>();
    settings->setMinFilter(base::Texture::FilterLinear);
    settings->setAddressMode(base::Texture::AddressModeClampToEdge);
    settings->setUseMipmaps(false);
    settings->setIgnoreSerialization(true);
    settings->setSourceEditable(false);
    auto texture = std::make_shared<draw::Texture>(&engine);
    texture->load(settings, target);
    candidate->drawMaterial(0)->setTexture(draw::TextureSlot::Albedo, texture);
    _drawable = std::move(candidate);
    _target = std::move(target);
    _loadedSize = physical;
    _painted = _painted && !replace;
    return true;
}
catch (const std::exception& error)
{
    std::cerr << "Cannot prepare UI panel " << _id << ": " << error.what() << '\n';
    return false;
}

void UserInterfaceComponent::onDrawUI(ui::LabelGenerator& label)
{
    using ui::Layout;
    const std::string greeting = "Hello World!";
    const auto count = std::to_string(_count);
    const std::string action = "Increment";
    const float group = float(Layout::calcTextHeight(greeting) + Layout::calcTextHeight(count) +
        Layout::calcButtonHeight(action) + 2 * Layout::getItemVerticalSpacing());
    const float top = (Layout::getContentRegionAvailHeight() - group) * 0.5f - Layout::getItemVerticalSpacing();
    if (top > 0)
    {
        Layout::spacing(int32_t(top));
    }
    const auto center = [width = _target->width()](uint32_t item)
    {
        Layout::padding(0, 0);
        Layout::sameLine(std::max(1, (int32_t(width) - int32_t(item)) / 2));
    };
    center(Layout::calcTextWidth(greeting));
    ui::Text::text(greeting);
    center(Layout::calcTextWidth(count));
    ui::Text::text(count);
    center(Layout::calcButtonWidth(action));
    if (ui::Button::button(label(action)))
    {
        ++_count;
    }
}

void UserInterfaceComponent::deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path&)
{
    json::ObjectReader reader(data);
    if (!reader.isValid())
    {
        std::cerr << "Invalid UI panel object.\n";
        return;
    }
    deserializeCommon(data);
    const auto number = [&](const char* key, float fallback)
    {
        const auto value = reader.getNumber(key);
        if (!value && !reader.isUndefined(key))
        {
            std::cerr << "Expected a number for UI panel property " << key << '\n';
        }
        return value.value_or(fallback);
    };
    setDimensions(number("width", _width), number("height", _height), number("pixelsPerUnit", _pixelsPerUnit));
    setUiScale(number("uiScale", 1.0f));
    setUpdateDistance(number("updateDistance", _updateDistance));
}

std::shared_ptr<json::JsonNode> UserInterfaceComponent::serializeReferences(const std::filesystem::path& base)
{
    auto result = Component::serialize(base);
    auto& object = result->objectValue();
    object["width"] = json::JSON(_width);
    object["height"] = json::JSON(_height);
    object["pixelsPerUnit"] = json::JSON(_pixelsPerUnit);
    object["uiScale"] = json::JSON(_uiScale);
    object["updateDistance"] = json::JSON(_updateDistance);
    return result;
}

std::shared_ptr<json::JsonNode> UserInterfaceComponent::serialize(const std::filesystem::path& base)
{
    return serializeReferences(base);
}

BG2E_SCENE_REGISTER_COMPONENT(UserInterfaceComponent);

}
