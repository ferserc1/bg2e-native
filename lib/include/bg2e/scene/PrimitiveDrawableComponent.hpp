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

namespace bg2e::scene {

enum class PrimitiveType
{
    Cube, Plane, Sphere, Cone, Cylinder, Torus
};

struct PrimitiveParameters {
    PrimitiveType type = PrimitiveType::Cube;
    float width = 1;
    float height = 1;
    float depth = 1;
    float radius = 0.5f;
    uint32_t slices = 32;
    uint32_t longitudes = 32;
    uint32_t latitudes = 16;
    float majorRadius = 0.4f;
    float minorRadius = 0.15f;
    uint32_t majorSegments = 32;
    uint32_t minorSegments = 16;
    bool invertFaces = false;

    bool operator==(const PrimitiveParameters&) const = default;
};

class BG2E_API PrimitiveDrawableComponent final : public DrawableRenderComponent {
  public:
    BG2E_COMPONENT_TYPE_NAME("PrimitiveDrawable");

    PrimitiveDrawableComponent();
    explicit PrimitiveDrawableComponent(PrimitiveType type);
    explicit PrimitiveDrawableComponent(const PrimitiveParameters& parameters);

    static bool valid(const PrimitiveParameters& parameters);
    const PrimitiveParameters& parameters() const
    {
        return _parameters;
    }
    bool setParameters(const PrimitiveParameters& parameters);

    PrimitiveType primitiveType() const
    {
        return _parameters.type;
    }
    bool setPrimitiveType(PrimitiveType value)
    {
        auto next = _parameters;
        next.type = value;
        return setParameters(next);
    }
    float width() const
    {
        return _parameters.width;
    }
    bool setWidth(float value)
    {
        auto next = _parameters;
        next.width = value;
        return setParameters(next);
    }
    float height() const
    {
        return _parameters.height;
    }
    bool setHeight(float value)
    {
        auto next = _parameters;
        next.height = value;
        return setParameters(next);
    }
    float depth() const
    {
        return _parameters.depth;
    }
    bool setDepth(float value)
    {
        auto next = _parameters;
        next.depth = value;
        return setParameters(next);
    }
    float radius() const
    {
        return _parameters.radius;
    }
    bool setRadius(float value)
    {
        auto next = _parameters;
        next.radius = value;
        return setParameters(next);
    }
    uint32_t slices() const
    {
        return _parameters.slices;
    }
    bool setSlices(uint32_t value)
    {
        auto next = _parameters;
        next.slices = value;
        return setParameters(next);
    }
    uint32_t longitudes() const
    {
        return _parameters.longitudes;
    }
    bool setLongitudes(uint32_t value)
    {
        auto next = _parameters;
        next.longitudes = value;
        return setParameters(next);
    }
    uint32_t latitudes() const
    {
        return _parameters.latitudes;
    }
    bool setLatitudes(uint32_t value)
    {
        auto next = _parameters;
        next.latitudes = value;
        return setParameters(next);
    }
    float majorRadius() const
    {
        return _parameters.majorRadius;
    }
    bool setMajorRadius(float value)
    {
        auto next = _parameters;
        next.majorRadius = value;
        return setParameters(next);
    }
    float minorRadius() const
    {
        return _parameters.minorRadius;
    }
    bool setMinorRadius(float value)
    {
        auto next = _parameters;
        next.minorRadius = value;
        return setParameters(next);
    }
    uint32_t majorSegments() const
    {
        return _parameters.majorSegments;
    }
    bool setMajorSegments(uint32_t value)
    {
        auto next = _parameters;
        next.majorSegments = value;
        return setParameters(next);
    }
    uint32_t minorSegments() const
    {
        return _parameters.minorSegments;
    }
    bool setMinorSegments(uint32_t value)
    {
        auto next = _parameters;
        next.minorSegments = value;
        return setParameters(next);
    }
    bool invertFaces() const
    {
        return _parameters.invertFaces;
    }
    bool setInvertFaces(bool value)
    {
        auto next = _parameters;
        next.invertFaces = value;
        return setParameters(next);
    }

    std::shared_ptr<draw::Drawable> drawable()
    {
        return _drawable;
    }
    std::shared_ptr<const draw::Drawable> drawable() const override
    {
        return _drawable;
    }
    bool renderable(bool = false) const override
    {
        return resourcesLoaded();
    }
    base::MaterialAttributes& material(uint32_t index = 0);
    bool resourcesDirty() const;

    // Run only with frame producers stopped. Returns true on publication.
    bool prepareResources(draw::Engine& engine) noexcept;
    static bool prepareResources(Node* root, draw::Engine& engine) noexcept;
    void update(float delta) override;
    void loadResources(draw::Engine& engine, SceneLoadProgress* progress = nullptr) override;
    void releaseResources();

    std::shared_ptr<Component> clone() const override;
    void deserialize(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& basePath) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& basePath) override;
    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path& basePath) override;

    std::optional<ComponentIssue> checkCompatibility(const Component& other) const override;
    void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const override;

  private:
    PrimitiveParameters _parameters, _published;
    std::shared_ptr<draw::Drawable> _drawable;
    bool _dirty = true;
    bool _invalid = false;
    bool _failed = false;

    bool prepare(draw::Engine& engine, SceneLoadProgress* progress) noexcept;
};

}
