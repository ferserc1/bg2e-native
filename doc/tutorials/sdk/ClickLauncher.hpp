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

#include <bg2e/base/Log.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/math/glm.hpp>
#include <bg2e/plugin/ComponentRegistrar.hpp>
#include <bg2e/reflection/Builder.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/Scene.hpp>

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace workshop {

class ClickLauncher final : public bg2e::scene::Component {
  public:
    BG2E_COMPONENT_TYPE_NAME("workshop.ClickLauncher")

    enum class Axis { MinusZ, PlusZ, MinusX, PlusX, MinusY, PlusY };

    std::string projectile() const { return _projectile; }
    void setProjectile(std::string path) { _projectile = std::move(path); }
    Axis axis() const { return _axis; }
    void setAxis(Axis value)
    {
        _axis = value >= Axis::MinusZ && value <= Axis::PlusY ? value : Axis::MinusZ;
    }
    float lifetime() const { return _lifetime; }
    void setLifetime(float seconds)
    {
        if (std::isfinite(seconds) && seconds > 0)
        {
            _lifetime = seconds;
        }
    }

    std::shared_ptr<Component> clone() const override
    {
        auto copy = std::make_shared<ClickLauncher>();
        copy->_projectile = _projectile;
        copy->_axis = _axis;
        copy->_lifetime = _lifetime;
        copy->setPriority(priority());
        copy->setIgnoreSerialization(ignoreSerialization());
        return copy;
    }

    using Json = std::shared_ptr<bg2e::json::JsonNode>;

    Json serialize(const std::filesystem::path& path) override
    {
        using bg2e::json::JSON;
        auto data = Component::serialize(path);
        auto& fields = data->objectValue();
        fields["projectile"] = JSON(_projectile);
        fields["axis"] = JSON(static_cast<int>(_axis));
        fields["lifetime"] = JSON(_lifetime);
        return data;
    }

    Json serializeReferences(const std::filesystem::path& path) override
    {
        return serialize(path);
    }

    void deserialize(Json data, const std::filesystem::path&) override
    {
        deserializeCommon(data);
        bg2e::json::ObjectReader reader(data);
        setProjectile(reader.getString("projectile").value_or("primitives/sphere"));
        setAxis(static_cast<Axis>(reader.getInteger<int>("axis").value_or(0)));
        setLifetime(reader.getNumber("lifetime").value_or(2.0f));
    }

    void mouseButtonDown(int button, int, int) override
    {
        if (button != 0 || !scene() || !scene()->isSimulating())
        {
            return;
        }
        auto* domain = physicsDomain();
        if (!domain)
        {
            bg2e_log_warning << "Click Launcher needs a Physics Domain ancestor" << bg2e_log_end;
            return;
        }

        // Snapshot the muzzle pose now. The camera may move before attachment.
        const auto origin = domain->relativePosition(ownerNode());
        const auto velocity = 50.0f * domain->relativeDirection(ownerNode(), localDirection());
        domain->ownerNode()->spawnFromLibrary(_projectile,
            [origin, velocity, seconds = _lifetime](bg2e::scene::Node& ball)
        {
            using namespace bg2e::scene;
            if (!ball.transform() || !ball.drawableInstance() || !ball.children().empty() ||
                ball.collider() || ball.rigidBody())
            {
                throw std::invalid_argument("Click Launcher expects a unit sphere model");
            }
            ball.setName("Projectile");
            ball.transform()->setScale(0.2f)->setTranslation(origin);

            auto shape = std::make_shared<ColliderComponent>();
            auto geometry = shape->settings();
            geometry.kind = ColliderComponent::Kind::Sphere;
            geometry.radius = 0.5f; // The body transform also scales the collider.
            shape->setSettings(geometry);
            ball.addComponent(shape);

            auto body = std::make_shared<RigidBodyComponent>();
            auto motion = body->settings();
            motion.mode = RigidBodyComponent::Mode::Dynamic;
            // Start with Discrete for the tunneling experiment in the quickstart.
            motion.linearVelocity = velocity;
            motion.triggerMask = 0; // Do not activate the Workshop trigger zones.
            body->setSettings(motion);
            ball.addComponent(body);
            ball.addComponent(std::make_shared<Expiry>(seconds));
        });
    }

  private:
    // Runtime only. Each spawned node owns a separate countdown.
    class Expiry final : public bg2e::scene::Component {
      public:
        BG2E_COMPONENT_TYPE_NAME("workshop.ProjectileExpiry")

        explicit Expiry(float seconds) : _remaining(seconds)
        {
            setIgnoreSerialization(true);
        }

        std::shared_ptr<Component> clone() const override
        {
            return std::make_shared<Expiry>(_remaining);
        }

        void simulationUpdate(float delta) override
        {
            if (_remaining > 0)
            {
                _remaining -= delta;
                if (_remaining <= 0)
                {
                    despawn();
                }
            }
        }

      private:
        float _remaining;
    };

    glm::vec3 localDirection() const
    {
        switch (_axis)
        {
        case Axis::PlusZ: return {0, 0, 1};
        case Axis::MinusX: return {-1, 0, 0};
        case Axis::PlusX: return {1, 0, 0};
        case Axis::MinusY: return {0, -1, 0};
        case Axis::PlusY: return {0, 1, 0};
        default: return {0, 0, -1};
        }
    }

    std::string _projectile = "primitives/sphere";
    Axis _axis = Axis::MinusZ;
    float _lifetime = 2.0f;
};

inline bg2e::reflection::TypeInfo clickLauncherType()
{
    using T = ClickLauncher;
    bg2e::reflection::TypeInfoBuilder<T> type(T::staticTypeName());
    type.displayName("Click Launcher");
    type.property("projectile", &T::projectile, &T::setProjectile).displayName("Library path");
    type.property("axis", &T::axis, &T::setAxis).displayName("Launch axis")
        .enumValue("-Z", T::Axis::MinusZ).enumValue("+Z", T::Axis::PlusZ)
        .enumValue("-X", T::Axis::MinusX).enumValue("+X", T::Axis::PlusX)
        .enumValue("-Y", T::Axis::MinusY).enumValue("+Y", T::Axis::PlusY);
    type.property("lifetime", &T::lifetime, &T::setLifetime).displayName("Lifetime (s)").min(0.01);
    return type.build();
}

inline void registerClickLauncher(bg2e::plugin::ComponentRegistrar& registrar)
{
    using T = ClickLauncher;
    if (registrar.registerEditableComponent<T>(clickLauncherType()) ==
        bg2e::plugin::ComponentRegistrar::Result::Registered)
    {
        // The ID path is a runtime catalog lookup. It never names a private file.
        registrar.declareNoFileDependencies(T::staticTypeName());
    }
}

} // namespace workshop
