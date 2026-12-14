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

#include <bg2e/scene/Component.hpp>
#include <bg2e/math/all.hpp>
#include <bg2e/app/Mouse.hpp>

namespace bg2e {
namespace scene {

class BG2E_API OrbitCameraComponent : public Component {
  public:
    void collectDependencyIssues(const ComponentValidationContext& context,
        std::vector<ComponentIssue>& issues) const override;

    BG2E_COMPONENT_TYPE_NAME("OrbitCameraController");

    std::shared_ptr<Component> clone() const override;

    void deserialize(std::shared_ptr<json::JsonNode> jsonData, const std::filesystem::path& basePath) override;
    std::shared_ptr<json::JsonNode> serializeReferences(const std::filesystem::path& basePath) override;

    std::shared_ptr<json::JsonNode> serialize(const std::filesystem::path&) override;

    // Accessors
    // Enabled
    inline bool enabled() const
    {
        return _enabled;
    }
    inline void setEnabled(bool value)
    {
        _enabled = value;
        synchronizeMouseTargets();
    }

    // Rotation (yaw, pitch)
    inline const glm::vec2& rotation() const
    {
        return _rotation;
    }
    inline void setRotation(const glm::vec2& r)
    {
        _rotation = r;
        _targetRotation = r;
    }

    // Distance
    inline float distance() const
    {
        return _distance;
    }
    inline void setDistance(float d)
    {
        _distance = d;
        _targetDistance = d;
    }

    // Center
    inline const glm::vec3& center() const
    {
        return _center;
    }
    inline void setCenter(const glm::vec3& c)
    {
        _center = c;
        _targetCenter = c;
    }

    // Rotation speed
    inline float rotationSpeed() const
    {
        return _rotationSpeed;
    }
    inline void setRotationSpeed(float s)
    {
        _rotationSpeed = s;
    }

    // Wheel speed
    inline float wheelSpeed() const
    {
        return _wheelSpeed;
    }
    inline void setWheelSpeed(float s)
    {
        _wheelSpeed = s;
    }

    // Min focus
    inline float minFocus() const
    {
        return _minFocus;
    }
    inline void setMinFocus(float f)
    {
        _minFocus = f;
    }

    // Pitch limits
    inline float minPitch() const
    {
        return _minPitch;
    }
    inline void setMinPitch(float v)
    {
        _minPitch = v;
    }

    inline float maxPitch() const
    {
        return _maxPitch;
    }
    inline void setMaxPitch(float v)
    {
        _maxPitch = v;
    }

    // Distance limits
    inline float minDistance() const
    {
        return _minDistance;
    }
    inline void setMinDistance(float v)
    {
        _minDistance = v;
    }

    inline float maxDistance() const
    {
        return _maxDistance;
    }
    inline void setMaxDistance(float v)
    {
        _maxDistance = v;
    }

    // Bounds for X, Y, Z
    inline float maxX() const
    {
        return _maxX;
    }
    inline void setMaxX(float v)
    {
        _maxX = v;
    }

    inline float minX() const
    {
        return _minX;
    }
    inline void setMinX(float v)
    {
        _minX = v;
    }

    inline float maxY() const
    {
        return _maxY;
    }
    inline void setMaxY(float v)
    {
        _maxY = v;
    }

    inline float minY() const
    {
        return _minY;
    }
    inline void setMinY(float v)
    {
        _minY = v;
    }

    inline float maxZ() const
    {
        return _maxZ;
    }
    inline void setMaxZ(float v)
    {
        _maxZ = v;
    }

    inline float minZ() const
    {
        return _minZ;
    }
    inline void setMinZ(float v)
    {
        _minZ = v;
    }

    inline float panSpeed() const
    {
        return _panSpeed;
    }
    inline void setPanSpeed(float s)
    {
        _panSpeed = s;
    }

    // Displacement speed
    inline float displacementSpeed() const
    {
        return _displacementSpeed;
    }
    inline void setDisplacementSpeed(float v)
    {
        _displacementSpeed = v;
    }

    // Time-based movement and mouse smoothing
    float movementSpeedScale() const
    {
        return _movementSpeedScale;
    }
    void setMovementSpeedScale(float value)
    {
        _movementSpeedScale = value >= 0.0f ? value : 0.0f;
    }

    float mouseSmoothingTime() const
    {
        return _mouseSmoothingTime;
    }
    void setMouseSmoothingTime(float value)
    {
        _mouseSmoothingTime = value >= 0.0f ? value : 0.0f;
    }

    void setRotateButtons(bool left, bool middle, bool right)
    {
        _rotationButtons = {left, middle, right};
    }

    void setPanButtons(bool left, bool middle, bool right)
    {
        _panButtons = {left, middle, right};
    }

    void setZoomButtons(bool left, bool middle, bool right)
    {
        _zoomButtons = {left, middle, right};
    }

    // Initial Rotation
    inline const glm::vec2& initialRotation() const
    {
        return _initialRotation;
    }
    inline void setInitialRotation(const glm::vec2& r)
    {
        _initialRotation = r;
    }

    // Initial Distance
    inline float initialDistance() const
    {
        return _initialDistance;
    }
    inline void setInitialDistance(float d)
    {
        _initialDistance = d;
    }

    // Initial Center
    inline const glm::vec3& initialCenter() const
    {
        return _initialCenter;
    }
    inline void setInitialCenter(const glm::vec3& c)
    {
        _initialCenter = c;
    }

    void resizeViewport(const math::Viewport& vp) override;
    void update(float delta) override;

    void mouseButtonDown(int button, int x, int y) override;
    void mouseButtonUp(int button, int x, int y) override;
    void mouseMove(int x, int y) override;
    // Route a tool-owned pointer gesture using the button captured on press.
    void moveCapturedButton(int button, int x, int y);
    void mouseWheel(int deltaX, int deltaY) override;

    void keyDown(const app::KeyEvent& keyEvent) override;
    void keyUp(const app::KeyEvent& keyEvent) override;

    // Clear held input without replacing the controller or resetting its pose.
    void cancelInput();
    void focusLost() override
    {
        cancelInput();
    }

    void reset();
    void centerOnTarget(bg2e::scene::Node* target);

  protected:
    struct MouseButtons {
        bool left;
        bool middle;
        bool right;
    };

    MouseButtons _rotationButtons = {true, false, false};
    MouseButtons _panButtons = {false, false, true};
    MouseButtons _zoomButtons = {false, true, false};

    glm::vec2 _initialRotation = {0.0f, 0.0f};
    float _initialDistance = 5.0f;
    glm::vec3 _initialCenter = {0.0f, 0.0f, 0.0f};

    glm::vec2 _rotation = {0.0f, 0.0f};
    float _distance = 5.0f;
    glm::vec3 _center = {0.0f, 0.0f, 0.0f};
    float _rotationSpeed = 0.2f;
    float _wheelSpeed = 0.5f;
    float _minFocus = 2.0f;

    float _minPitch = -85.0f;
    float _maxPitch = 85.0f;
    float _minDistance = std::numeric_limits<float>::min();
    float _maxDistance = 24.0f;

    float _maxX = 45.0f;
    float _minX = -45.0f;
    float _maxY = 45.0f;
    float _minY = -45.0f;
    float _maxZ = 45.0f;
    float _minZ = -45.0f;

    // Legacy displacement speed is calibrated at 60 frames per second.
    float _displacementSpeed = 0.1f;
    float _movementSpeedScale = 1.0f;
    float _mouseSmoothingTime = 0.05f;

    glm::vec2 _targetRotation = _rotation;
    glm::vec3 _targetCenter = _center;
    float _targetDistance = _distance;

    void synchronizeMouseTargets();
    void clampMouseTargets();

    static constexpr float _flightDistance = 0.02f;
    float _savedDistance = 0.0f;
    bool _isFlying = false;

    bool _enabled = true;

    float _panSpeed = 1.0f;

    bool _mouseButtonPressed = false;

    struct KeyState {
        bool w = false;
        bool a = false;
        bool s = false;
        bool d = false;
        bool q = false;
        bool e = false;
        bool space = false;
    };
    KeyState _keys;

    glm::vec2 _lastPos;
    uint32_t _viewportWidth;
    uint32_t _viewportHeight;

    enum OrbitAction
    {
        None = 0,
        Rotate,
        Pan,
        Zoom
    };

    inline bool matchMouseState(const MouseButtons& buttons)
    {
        return app::Mouse::leftButtonPressed() == buttons.left &&
               app::Mouse::middleButtonPressed() == buttons.middle &&
               app::Mouse::rightButtonPressed() == buttons.right;
    }

    OrbitAction getOrbitAction();
    void movePointer(int x, int y, OrbitAction action);
};

}
}
