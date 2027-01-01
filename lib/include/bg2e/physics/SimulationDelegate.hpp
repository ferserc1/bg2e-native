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

#include <bg2e/app/InputDelegate.hpp>
#include <bg2e/app/Shortcuts.hpp>
#include <bg2e/scene/InputVisitor.hpp>
#include <bg2e/physics/all.hpp>
#include <bg2e/scene/Scene.hpp>
#include <optional>
#include <unordered_map>

namespace bg2e::physics {

class SimulationJobs;
class SimulationBody;

class BG2E_API SimulationDelegate : public app::InputDelegate {
public:
    SimulationDelegate();
    virtual ~SimulationDelegate();
    SimulationDelegate(const SimulationDelegate&) = delete;
    SimulationDelegate& operator=(const SimulationDelegate&) = delete;

    void start(std::shared_ptr<scene::Scene> scene);
    void stop() noexcept;
    void update(float seconds);
    bool isRunning() const;
    scene::Scene* scene() const;

    struct Shortcuts {
        app::Shortcuts::ShortcutData stop;
        app::Shortcuts::ShortcutData releaseCursor;
    };

    // Local bindings for applications without a workspace shortcut dispatcher.
    // Key and modifier fields only. An unknown key leaves the action unbound.
    void setShortcuts(const Shortcuts& shortcuts);
    bool captureCursor();
    bool releaseCursor() noexcept;

    // Suspend an existing capture until the application resumes it. A later
    // explicit capture or release supersedes this request, even if redundant.
    bool releaseIfNeeded() noexcept;
    bool restoreCapture();
    bool captureSuspended() const;

    bool mouseInputCaptured() const override
    {
        return relativeMouseMode();
    }

    void keyDown(const app::KeyEvent& event) override;
    void keyUp(const app::KeyEvent& event) override;
    void mouseMove(int x, int y) override;
    void relativeMouseMove(int dx, int dy) override;
    void mouseButtonDown(int button, int x, int y) override;
    void mouseButtonUp(int button, int x, int y) override;
    void mouseWheel(int dx, int dy) override;
    void focusLost() override;

    size_t domainCount() const
    {
        return _domains.size();
    }
    bg2e::physics::World& world(size_t index)
    {
        return *_domains.at(index).world;
    }

    bg2e::scene::Node& domainNode(size_t index) const
    {
        return *_domains.at(index).node;
    }
    bool suspended(size_t index) const
    {
        return _domains.at(index).paused;
    }
    const std::vector<bg2e::scene::Node*>& rigidOwners() const
    {
        return _rigidOwners;
    }

    // Only the session thread may call these between synchronous steps.
    void setSuspensionAnchor(std::weak_ptr<bg2e::scene::Node> node);
    void transfer(const bg2e::scene::Node& owner, size_t destination);
    void drivePlatform(const scene::Node& owner, glm::vec3 travel);
    void drivePlatform(const scene::Node& owner);
    void teleport(const scene::Node& owner, glm::dvec3 feet);
    BodyHandle body(const scene::Node& owner) const;
    bool ownsBody(const scene::Node& owner) const;

private:
    struct Domain {
        std::shared_ptr<bg2e::scene::Node> node;
        std::unique_ptr<bg2e::physics::World> world;
        std::vector<SimulationBody*> bodies{};
        double elapsed = 0;
        bool paused = false;
        bool due = false;
    };

    struct Character {
        std::shared_ptr<bg2e::scene::Node> node;
        size_t domain;
        bg2e::physics::CharacterSettings settings;
        bg2e::physics::CharacterHandle handle{};
        glm::vec3 command{0};
        size_t participant = SIZE_MAX;
        bool registered = false;
    };

    bool releaseMouse(bool temporary) noexcept;

    friend class scene::UIInteractionComponent;
    std::weak_ptr<scene::UIInteractionComponent>& interaction();

    struct TriggerState;
    std::unique_ptr<TriggerState> _triggers;

    friend class scene::Node;
    void initialize();
    void bindSubtree(scene::Node& root);
    void attachSubtree(scene::Node& root);
    void validateRemoval(scene::Node& root) const;
    void detachSubtree(scene::Node& root);
    void prepareContacts(bool initializing);
    void collectContacts();
    void dispatchContacts();
    void updateParticipantDomain(const scene::Node& root, size_t destination);
    void transferCharacter(Character& character, size_t destination);
    void publishCharacter(Character& character);

    app::Shortcuts _shortcuts;
    std::optional<uint64_t> _suspendedAt;
    bool _releasingCursor = false;
    scene::InputVisitor _input;
    std::vector<Character> _characters;
    struct Participant {
        std::shared_ptr<scene::Component> component;
        std::weak_ptr<scene::Node> node;
        size_t domain;
    };
    std::vector<Participant> _participants;
    size_t _started = 0;
    bg2e::physics::Runtime _runtime;
    std::shared_ptr<bg2e::scene::Scene> _scene;
    std::vector<Domain> _domains;
    std::vector<std::unique_ptr<SimulationBody>> _bodies;
    std::unordered_map<const bg2e::scene::Node*, SimulationBody*> _owners;
    std::vector<bg2e::scene::Node*> _rigidOwners;
    std::weak_ptr<bg2e::scene::Node> _suspensionAnchor;
    double _globalElapsed = 0;
    std::vector<bg2e::physics::World*> _batch;
    std::unique_ptr<SimulationJobs> _jobs;
};

}
