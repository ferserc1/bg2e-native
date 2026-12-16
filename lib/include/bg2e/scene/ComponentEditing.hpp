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

#include <bg2e/app/CommandTransaction.hpp>
#include <bg2e/reflection/TypeInfo.hpp>
#include <bg2e/scene/Component.hpp>

#include <any>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bg2e::scene::editing {

struct PropertySegment {
    std::string ownerType;
    std::string property;
    std::string subtypeKey;
    bool subtypeObject = false;
};

using PropertyPath = std::vector<PropertySegment>;

struct PropertyEdit {
    PropertyPath path;
    reflection::PropertyType type;
    std::any proposed;
};

// Only application types explicitly registered for editing are discoverable.
// The returned metadata is borrowed. Hold the registry read lease while using it.
BG2E_API bool isEditableComponent(const std::string& type);
BG2E_API const reflection::TypeInfo* editableType(const std::string& type);

// Also recognizes built-ins with reversible editing support.
BG2E_API bool supportsComponent(const Component& component);

// No value means success. Reads the current value without calling the setter.
BG2E_API std::optional<std::string> validateProperty(Component& component,
    const PropertyEdit& edit);

enum class NodeEdit { Insert, Remove, Reparent, Replace };

// Factory and clone results are detached. Invalid candidates throw before publication.
BG2E_API std::shared_ptr<Component> createComponent(const std::string& type);
BG2E_API std::shared_ptr<Component> cloneComponent(const Component& source);
BG2E_API std::shared_ptr<Node> cloneBranch(const Node& source);
BG2E_API void validateBranch(const Node& root);

// Use an entries-only history at a stopped scene boundary. The caller owns
// document generation, scene selections, renderer refresh and safe retirement.
BG2E_API std::unique_ptr<app::Command> editMembership(
    std::weak_ptr<Node> node, std::shared_ptr<Component> original,
    std::shared_ptr<Component> replacement);
BG2E_API std::unique_ptr<app::Command> editNodes(
    NodeEdit operation, std::vector<std::shared_ptr<Node>> targets,
    std::weak_ptr<Node> destination, std::shared_ptr<Node> replaced);

// Execute directly or pass PropertyEdit updates through CommandHistory.
// The component must stay attached to the same node throughout each edit.
BG2E_API std::unique_ptr<app::CommandTransaction> editProperty(
    std::weak_ptr<Component> target, PropertyEdit edit);

}
