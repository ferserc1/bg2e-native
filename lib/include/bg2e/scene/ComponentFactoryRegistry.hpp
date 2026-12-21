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
#include <bg2e/base/RegistrationOwner.hpp>

#include <unordered_map>
#include <string>
#include <functional>
#include <memory>
#include <filesystem>
#include <utility>
#include <vector>
#include <cstdint>
#include <typeinfo>

namespace bg2e::reflection {
struct TypeInfo;
}

namespace bg2e::scene::editing::detail {
struct Registration;
}

namespace bg2e::db {
class LibraryResolver;
}

namespace bg2e {

namespace scene {

class BG2E_API ComponentFactoryRegistry {
  public:
    using DefaultCreator = std::function<Component*()>;

    static ComponentFactoryRegistry& get();

    using Owner = base::RegistrationOwner;
    enum class RegistrationResult
    {
        Registered, Duplicate, Invalid
    };

    RegistrationResult registerComponent(
        const std::string& componentName,
        DefaultCreator defaultCreator,
        Owner owner = 0);

    bool remove(const std::string& componentName, Owner owner);
    void removeOwner(Owner owner);
    std::vector<std::string> componentNames(Owner owner) const;
    Owner owner(const std::string& componentName) const;

    bool contains(const std::string& componentName) const;
    Component* createDefault(const std::string& componentName) const;

    // Construction uses registered defaults and the graphics-free parser. Unknown types warn and return nullptr; callers
    // skip them. Invalid registered constructors/data/resources still fail.
    Component* create(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& basePath);
    Component* create(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& basePath,
        const db::LibraryResolver& resolver, const std::string& nodeName);
    Component* create(std::shared_ptr<json::JsonNode> data, const std::filesystem::path& basePath,
        draw::Engine& engine, SceneLoadProgress* progress = nullptr);

  private:
    friend struct editing::detail::Registration;

    struct FactoryEntry {
        DefaultCreator createDefault;
        Owner owner = 0;
        const std::type_info* editableClass = nullptr;
        std::weak_ptr<const reflection::TypeInfo> editableMetadata{};
    };

    std::unordered_map<std::string, FactoryEntry> _registry;
    static ComponentFactoryRegistry* _registrySingleton;
};

template <typename ComponentT>
class RegisterComponent {
  public:
    RegisterComponent()
    {
        ComponentFactoryRegistry::get().registerComponent(
            ComponentT::staticTypeName(),
            []
            {
                return new ComponentT();
            });
    }
};

}
}

#define BG2E_SCENE_REGISTER_COMPONENT(ComponentClass) \
    RegisterComponent<ComponentClass> _registerComponentInstance##ComponentClass;
