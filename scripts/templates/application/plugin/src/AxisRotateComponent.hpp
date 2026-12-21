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

#include <bg2e/math/glm.hpp>
#include <bg2e/plugin/ComponentRegistrar.hpp>
#include <bg2e/scene/Component.hpp>
#include <filesystem>
#include <memory>
#include <vector>

namespace application {

class AxisRotateComponent final : public bg2e::scene::Component {
  public:
    BG2E_COMPONENT_TYPE_NAME("AxisRotateComponent")

    enum class Axis { X = 0, Y = 1, Z = 2 };

    Axis axis() const;
    void setAxis(Axis value);
    float angularSpeed() const;
    void setAngularSpeed(float value);
    float frequency() const;
    void setFrequency(float value);
    float amplitude() const;
    void setAmplitude(float value);

    std::shared_ptr<Component> clone() const override;
    std::shared_ptr<bg2e::json::JsonNode> serialize(
        const std::filesystem::path& path) override;
    std::shared_ptr<bg2e::json::JsonNode> serializeReferences(
        const std::filesystem::path& path) override;
    void deserialize(std::shared_ptr<bg2e::json::JsonNode> data,
        const std::filesystem::path&) override;

    void collectDependencyIssues(
        const bg2e::scene::ComponentValidationContext& context,
        std::vector<bg2e::scene::ComponentIssue>& issues) const override;

    void simulationStarted() override;
    void simulationUpdate(float delta) override;
    void simulationStopped() noexcept override;

  protected:
    void willRemoveFromNode(bg2e::scene::Node*) override;

  private:
    Axis _axis = Axis::Y;
    float _angularSpeed = 90.0f;
    float _frequency = 1.0f;
    float _amplitude = 0.5f;

    std::weak_ptr<Component> _target;
    glm::mat4 _base{1.0f};
    float _angle = 0.0f;
    float _phase = 0.0f;

    void restore() noexcept;
    void advance(float delta);
};

void registerAxisRotate(bg2e::plugin::ComponentRegistrar& registrar);

} // namespace application
