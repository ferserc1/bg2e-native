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

#pragma once

#include <bg2e/scene/DrawableRenderComponent.hpp>
#include <bg2e/ui/LabelGenerator.hpp>

namespace bg2e::ui::detail {
class TextureUserInterface;
}

namespace bg2e::scene {

// A centered XY panel facing local +Z. The node transform never changes pixel density.
class BG2E_API UserInterfaceComponent : public DrawableRenderComponent {
public:
    BG2E_COMPONENT_TYPE_NAME("UserInterface");

    UserInterfaceComponent();

    float width() const
    {
        return _width;
    }
    float height() const
    {
        return _height;
    }
    float pixelsPerUnit() const
    {
        return _pixelsPerUnit;
    }
    float uiScale() const
    {
        return _uiScale;
    }
    float updateDistance() const
    {
        return _updateDistance;
    }
    glm::uvec2 textureSize() const;

    void setWidth(float value);
    void setHeight(float value);
    void setPixelsPerUnit(float value);
    // Scales widget metrics inside the panel without changing the quad or target.
    void setUiScale(float value);
    // Zero disables the distance cutoff. A frozen panel keeps its last texture.
    void setUpdateDistance(float value);

    // Derived plugins may opt into these fields when registering their own type.
    template<class Builder>
    static void registerProperties(Builder& type)
    {
        using Panel = UserInterfaceComponent;
        type.template accessor<float>("width", &Panel::width, &Panel::setWidth)
            .displayName("Width").step(0.01);
        type.template accessor<float>("height", &Panel::height, &Panel::setHeight)
            .displayName("Height").step(0.01);
        type.template accessor<float>("pixelsPerUnit", &Panel::pixelsPerUnit, &Panel::setPixelsPerUnit)
            .displayName("Pixels per unit").step(1);
        type.template accessor<float>("uiScale", &Panel::uiScale, &Panel::setUiScale)
            .displayName("UI Scale").drag().min(minUiScale).step(0.01)
            .tooltip("Scale text and widget spacing without resizing the panel or its texture.");
        type.template accessor<float>("updateDistance", &Panel::updateDistance, &Panel::setUpdateDistance)
            .displayName("Update distance").min(0).step(0.1);
    }

    std::shared_ptr<const draw::Drawable> drawable() const override;
    bool renderable(bool forPicking = false) const override;
    std::optional<ComponentIssue> checkCompatibility(const Component& other) const override;

    // Run at the stopped resource boundary, before draw queue extraction.
    bool prepareResources(draw::Engine& engine);
    void releaseResources();
    void loadResources(draw::Engine& engine, SceneLoadProgress* progress = nullptr) override;

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& base) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& base) override;

protected:
    UserInterfaceComponent(const UserInterfaceComponent& other);
    UserInterfaceComponent& operator=(const UserInterfaceComponent&) = delete;

    virtual void onDrawUI(ui::LabelGenerator& label);

private:
    friend class ui::detail::TextureUserInterface;

    void setDimensions(float width, float height, float density);
    std::shared_ptr<draw::Drawable> makeDrawable() const;

    static constexpr float minUiScale = 0.1f;

    float _width = 0.4f;
    float _height = 0.3f;
    float _pixelsPerUnit = 2000;
    float _uiScale = 1.0f;
    float _updateDistance = 5;
    const uint64_t _id;
    uint64_t _count = 0;
    glm::vec2 _loadedSize{0};
    std::shared_ptr<draw::Drawable> _drawable;
    std::shared_ptr<gpu::Image> _target;
    bool _painted = false;
};

}
