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

#include <bg2e/ui/ComponentInspector.hpp>
#include <bg2e/ui/ReflectionWidget.hpp>
#include <bg2e/reflection/Registry.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/scene/ComponentIssues.hpp>
#include <bg2e/scene/Component.hpp>
#include "../scene/EditingRegistration.hpp"
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/ui/Layout.hpp>
#include <bg2e/ui/Text.hpp>
#include <bg2e/ui/Group.hpp>
#include <bg2e/ui/Button.hpp>

#include <bg2e/app/MainLoop.hpp>

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <string_view>
#include <stdexcept>
#include <memory>
#include <any>
#include <filesystem>
#include <vector>

namespace bg2e {
namespace ui {

namespace {

void drawNodeIdentifier(const scene::Node& node)
{
    const auto& id = node.identifier();
    ImGui::PushID(id.c_str());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Node ID");
    ImGui::SameLine();
    if (ImGui::Button("Copy ID"))
    {
        ImGui::SetClipboardText(id.c_str());
    }
    auto value = id;
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##node-id", value.data(), value.size() + 1,
        ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_AutoSelectAll);
    ImGui::PopID();
}

void wrappedText(const std::string& message)
{
    ImGui::PushTextWrapPos(0.0f);
    Text::text(message);
    ImGui::PopTextWrapPos();
}

// Inspect nested values through const accessors only. Scalar widgets get
// independent copies, so even a custom setter cannot reach the live component.
void drawReadOnlyProperties(const void* instance, const reflection::TypeInfo& info, uint32_t depth = 0)
{
    using reflection::PropertyType;
    const auto& registry = reflection::TypeRegistry::get();
    Group::pushId(info.typeName);
    for (const auto& property : info.properties)
    {
        Group::pushId(property.name);
        const auto& label = property.metadata.displayName.empty() ? property.name : property.metadata.displayName;
        if (property.type != PropertyType::Object && property.type != PropertyType::PolymorphicObject)
        {
            if (property.getter)
            {
                auto value = property.getter(instance);
                if (const auto* text = std::any_cast<std::string>(&value))
                {
                    wrappedText(label + ": " + *text);
                }
                else if (const auto* path = std::any_cast<std::filesystem::path>(&value))
                {
                    const auto utf8 = path->u8string();
                    wrappedText(label + ": " + std::string(utf8.begin(), utf8.end()));
                }
                else
                {
                    ReflectionWidget::editValue(value, property, false);
                }
            }
        }
        else if (Group::beginTree(label))
        {
            if (depth >= reflection::maxObjectDepth)
            {
                Text::text("Maximum inspection depth reached");
            }
            else if (property.type == PropertyType::Object)
            {
                const auto* child = property.objectGetter ? property.objectGetter(instance) : nullptr;
                const auto* type = registry.type(property.objectTypeName);
                if (child && type)
                {
                    drawReadOnlyProperties(child, *type, depth + 1);
                }
                else
                {
                    Text::text("Object unavailable");
                }
            }
            else
            {
                const auto* child = property.polymorphicObjectGetter ? property.polymorphicObjectGetter(instance) : nullptr;
                const auto& base = property.polymorphicBaseTypeName;
                const auto key = child && property.polymorphicTypeKey ? property.polymorphicTypeKey(instance) : std::string{};
                const auto* subtype = registry.subtype(base, key);
                const std::string typeLabel = subtype ? subtype->displayName : (child ? "Unknown" : "None");
                Text::text("Type: " + typeLabel);
                if (child && subtype)
                {
                    const auto* baseInfo = registry.type(base);
                    if (baseInfo && base != subtype->typeName)
                    {
                        drawReadOnlyProperties(child, *baseInfo, depth + 1);
                    }
                    const auto* derived = registry.subtypeObject(base, key, child);
                    const auto* type = registry.type(subtype->typeName);
                    if (derived && type)
                    {
                        drawReadOnlyProperties(derived, *type, depth + 1);
                    }
                }
            }
            Group::endTree();
        }
        Group::popId();
    }
    Group::popId();
}

struct ResourceSnapshot {
    const reflection::PropertyInfo* property = nullptr;
    std::filesystem::path value;
};

struct ComponentOption {
    std::string typeName;
    std::string displayName;
};

bool matchesFilter(std::string_view name, std::string_view filter)
{
    return filter.empty() || std::search(name.begin(), name.end(), filter.begin(), filter.end(),
        [](unsigned char a, unsigned char b)
        {
            return std::tolower(a) == std::tolower(b);
        }) != name.end();
}

std::vector<ComponentOption> availableComponents(const scene::Node& node, std::string_view filter)
{
    const auto& reflectionRegistry = reflection::TypeRegistry::get();
    const auto& factoryRegistry = scene::ComponentFactoryRegistry::get();
    const auto& nodeComponents = node.orderedComponents();
    std::vector<ComponentOption> result;

    // Keep incompatible types selectable. Only check registration, duplicate
    // membership and the user's search here.
    for (const auto& typeName : reflectionRegistry.typeNames())
    {
        if (!factoryRegistry.contains(typeName))
        {
            continue;
        }

        const bool alreadyAdded = std::any_of(
            nodeComponents.begin(),
            nodeComponents.end(),
            [&typeName](const std::shared_ptr<scene::Component>& component)
            {
                return component->typeName() == typeName;
            });
        if (alreadyAdded)
        {
            continue;
        }

        const auto* typeInfo = reflectionRegistry.type(typeName);
        const auto& displayName = typeInfo && !typeInfo->displayName.empty() ? typeInfo->displayName : typeName;
        if (matchesFilter(displayName, filter) || matchesFilter(typeName, filter))
        {
            result.push_back({typeName, displayName});
        }
    }

    std::sort(result.begin(), result.end(), [](const ComponentOption& lhs, const ComponentOption& rhs)
              {
                  return lhs.displayName < rhs.displayName;
              });
    return result;
}

std::filesystem::path resourceValue(
    const reflection::PropertyInfo& property,
    const void* instance)
{
    const auto value = property.getter(instance);
    return property.metadata.resourceValueType == reflection::PropertyType::String
               ? std::filesystem::path(std::any_cast<std::string>(value))
               : std::any_cast<std::filesystem::path>(value);
}

void restoreResource(
    const ResourceSnapshot& snapshot,
    void* instance)
{
    if (snapshot.property->metadata.resourceValueType == reflection::PropertyType::String)
    {
        snapshot.property->setter(instance, snapshot.value.string());
    }
    else
    {
        snapshot.property->setter(instance, snapshot.value);
    }
}

} // anonymous namespace

ComponentInspector::ComponentInspector(const ComponentInspector& other)
{
    *this = other;
}


ComponentInspector& ComponentInspector::operator=(const ComponentInspector& other)
{
    if (this != &other)
    {
        cancelInteraction();
        if (_editSession && _editSession->active())
        {
            *_issueFixFeedback = "Settle the component interaction before assigning the inspector";
            return *this;
        }
        _addComponentDialog.close();
        _readOnly = other._readOnly;
        _node = other._node;
        _validationRoot = other._validationRoot;
        _selectedComponentIndex = 0;
        _registryRevision = other._registryRevision;
        _onChanged = other._onChanged;
        _onResourceChanged = other._onResourceChanged;
        _onAddRequested = other._onAddRequested;
        _onRemoveRequested = other._onRemoveRequested;
        _onDrawComponent = other._onDrawComponent;
        _onActionRequested = other._onActionRequested;
        _onIssueFixRequested = other._onIssueFixRequested;
        onEditRequested(other._onEditRequested);
    }
    return *this;
}


void ComponentInspector::setReadOnly(bool readOnly)
{
    if (readOnly && !_readOnly)
    {
        cancelInteraction();
        _addComponentDialog.close();
    }
    _readOnly = readOnly;
}

void ComponentInspector::setNode(scene::Node* node)
{
    if (_node != node)
    {
        cancelInteraction();
        if (_editSession && _editSession->active())
        {
            throw std::logic_error("Settle the component interaction before rebinding");
        }
        _addComponentDialog.close();
        _node = node;
        _selectedComponentIndex = 0;
        _issueFixFeedback = std::make_shared<std::string>();
    }
}


void ComponentInspector::cancelInteraction()
{
    // Opening a modal triggers focus loss and cancels property edits in Composer.
    // The picker must survive that cancellation.
    if (_editSession)
    {
        _editSession->cancel();
    }
}


bool ComponentInspector::commitInteraction()
{
    return !_editSession || _editSession->commit();
}


bool ComponentInspector::interactionActive() const
{
    return _editSession && _editSession->active();
}


void ComponentInspector::onEditRequested(EditIntentHandler handler)
{
    cancelInteraction();
    if (_editSession && _editSession->active())
    {
        throw std::logic_error("Settle the component interaction before changing mutation owner");
    }
    _editSession.reset();
    _onEditRequested = handler;
    if (handler)
    {
        _editSession = std::make_unique<EditSession>(
            [this, handler = std::move(handler)](EditPhase phase, uint64_t id, const auto&, const std::any& value)
            {
                const auto& intent = std::any_cast<const ReflectionEditIntent&>(value);
                if (phase == EditPhase::Begin)
                {
                    _editTarget.reset();
                    if (_node && !intent.path.empty())
                    {
                        for (const auto& component : _node->orderedComponents())
                        {
                            if (component->typeName() == intent.path.front().ownerType)
                            {
                                _editTarget = component;
                                break;
                            }
                        }
                    }
                }
                auto target = _editTarget.lock();
                if (!target && phase != EditPhase::Cancel)
                {
                    return false;
                }
                return handler(target, phase, id, intent);
            });
    }
}


void ComponentInspector::onActionRequested(ActionIntentHandler handler)
{
    _onActionRequested = std::move(handler);
}


std::string ComponentInspector::drawComponentPicker()
{
    if (Button::button("Add Component"))
    {
        _componentFilter[0] = '\0';
        _selectedComponentIndex = 0;
        _addComponentDialog.setTitle("Add Component");
        const auto em = ImGui::GetFontSize();
        _addComponentDialog.setSize(static_cast<int>(28 * em), static_cast<int>(24 * em));
        _addComponentDialog.open();
    }

    std::string requestedType;
    _addComponentDialog.draw([&]()
    {
        const bool appearing = ImGui::IsWindowAppearing();
        if (appearing || (!ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)))
        {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1.0f);
        const bool edited = ImGui::InputTextWithHint("##filter", "Search components...",
            _componentFilter, sizeof(_componentFilter));

        const auto options = availableComponents(*_node, _componentFilter);
        const auto revision = reflection::TypeRegistry::get().revision();
        const bool reset = appearing || edited || revision != _registryRevision ||
            _selectedComponentIndex >= options.size();
        if (reset)
        {
            _registryRevision = revision;
            _selectedComponentIndex = 0;
        }

        const auto previous = _selectedComponentIndex;
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && _selectedComponentIndex > 0)
        {
            --_selectedComponentIndex;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && _selectedComponentIndex + 1 < options.size())
        {
            ++_selectedComponentIndex;
        }

        bool confirm = !appearing && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
            ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
        if (ImGui::BeginListBox("##components", ImVec2(-1.0f, -ImGui::GetFrameHeightWithSpacing())))
        {
            if (options.empty())
            {
                ImGui::TextDisabled(_componentFilter[0] ? "No matching components" : "No components available");
            }
            constexpr auto flags = ImGuiSelectableFlags_NoAutoClosePopups | ImGuiSelectableFlags_AllowDoubleClick;
            for (uint32_t index = 0; index < options.size(); ++index)
            {
                const auto& option = options[index];
                const bool selected = index == _selectedComponentIndex;
                ImGui::PushID(option.typeName.c_str());
                if (ImGui::Selectable(option.displayName.c_str(), selected, flags))
                {
                    _selectedComponentIndex = index;
                    confirm = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
                }
                if (selected && (reset || previous != index))
                {
                    const float top = ImGui::GetWindowPos().y;
                    if (reset || ImGui::GetItemRectMin().y < top)
                    {
                        ImGui::SetScrollHereY(0.0f);
                    }
                    else if (ImGui::GetItemRectMax().y > top + ImGui::GetWindowHeight())
                    {
                        ImGui::SetScrollHereY(1.0f);
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndListBox();
        }

        const bool add = Button::button("Add", false, options.empty());
        if (Button::button("Cancel", true))
        {
            _addComponentDialog.close();
        }
        else if ((add || confirm) && !options.empty())
        {
            requestedType = options[_selectedComponentIndex].typeName;
            _addComponentDialog.close();
        }
    });
    return requestedType;
}

void ComponentInspector::draw()
{
    if (_editSession)
    {
        _editSession->beginFrame();
    }
    struct SessionScope {
        std::unique_ptr<EditSession>& session;
        ~SessionScope()
        {
            if (session)
            {
                session->endFrame();
            }
        }
    } scope{_editSession};
    if (!_node)
    {
        Text::text("No selection");
        return;
    }

    bool changed = false;

    Text::text(_node->name());
    drawNodeIdentifier(*_node);

    const auto typeToAdd = _readOnly ? std::string{} : drawComponentPicker();
    if (!typeToAdd.empty())
    {
        cancelInteraction();
        if (interactionActive())
        {
            return;
        }
        if (_onAddRequested)
        {
            _onAddRequested(typeToAdd);
        }
        else if (auto* component = scene::ComponentFactoryRegistry::get().createDefault(typeToAdd))
        {
            _node->addComponent(component);
            changed = true;
        }
    }
    Text::separator("Components");

    if (!_issueFixFeedback->empty())
    {
        Text::text(*_issueFixFeedback);
    }
    const auto validationRoot = _validationRoot.lock();
    // Inspect current membership so each component's warning and help follow
    // changes made through Add, Remove, undo or redo.
    const auto issues = scene::validateNodeComponents(*_node, validationRoot.get());
    std::function<std::unique_ptr<app::Command>()> pendingFix;
    std::shared_ptr<scene::Component> pendingRemove;
    int id = 0;

    for (auto& comp : _node->orderedComponents())
    {
        const auto* typeInfo = reflection::TypeRegistry::get().type(comp->typeName());
        if (!typeInfo)
        {
            if (_readOnly)
            {
                Text::text(comp->typeName() + " (no reflected properties)");
            }
            continue;
        }
        Group::pushId(id++);

        auto headerTitle = !typeInfo->displayName.empty()
                                     ? typeInfo->displayName
                                     : comp->typeName();

        size_t errors = 0, warnings = 0;
        for (const auto& entry : issues)
        {
            if (entry.component.lock() == comp)
            {
                if (entry.issue.severity == scene::ComponentIssueSeverity::Error)
                {
                    ++errors;
                }
                else
                {
                    ++warnings;
                }
            }
        }
        if (errors || warnings)
        {
            headerTitle += " (" + std::to_string(errors) + " errors, " + std::to_string(warnings) + " warnings)";
        }
        // Counts change as dependencies are fixed; keep the expansion ID stable.
        headerTitle += "###component";

        // allowOverlap: the Remove button is drawn on top of the header row
        // (sameLine), so the header must not steal its mouse clicks.
        if (Group::collapsingHeader(headerTitle, true, !_readOnly))
        {
            if (!_readOnly)
            {
                const auto removeWidth = static_cast<int32_t>(
                    Layout::calcButtonWidth("Remove") + Layout::getItemHorizontalSpacing());
                Layout::sameLine(-removeWidth);
                if (Button::button("Remove"))
                {
                    pendingRemove = comp;
                }
            }

            int issueId = 0;
            for (const auto& entry : issues)
            {
                if (entry.component.lock() != comp)
                {
                    continue;
                }
                Group::pushId(issueId++);
                const auto& issue = entry.issue;
                const bool error = issue.severity == scene::ComponentIssueSeverity::Error;
                ImGui::PushStyleColor(ImGuiCol_Text, error ? ImVec4(1.0f, 0.35f, 0.3f, 1.0f) : ImVec4(1.0f, 0.8f, 0.25f, 1.0f));
                wrappedText(std::string(error ? "Error: " : "Warning: ") + issue.message);
                ImGui::PopStyleColor();
                if (!issue.help.empty())
                {
                    wrappedText(issue.help);
                }
                if (_readOnly)
                {
                    Group::popId();
                    continue;
                }
                int fixId = 0;
                for (const auto& fix : issue.fixes)
                {
                    Group::pushId(fixId++);
                    if (fix.createCommand && Button::button(fix.label))
                    {
                        pendingFix = fix.createCommand;
                    }
                    Text::tooltip(fix.description);
                    Group::popId();
                }
                Group::popId();
            }

            if (!_readOnly && _onDrawComponent)
            {
                _onDrawComponent(comp);
                Group::popId();
                continue;
            }

            // A project interface may precede Component in a multiply inherited type.
            void* instance = comp.get();
            if (scene::editing::detail::Registration::find(comp->typeName()))
            {
                const auto& component = *comp;
                if (!scene::editing::detail::Registration::find(comp->typeName(), &typeid(component)))
                {
                    Text::text("Component type does not match its editable registration");
                    Group::popId();
                    continue;
                }
                instance = dynamic_cast<void*>(comp.get());
            }

            if (_readOnly)
            {
                drawReadOnlyProperties(instance, *typeInfo);
                Group::popId();
                continue;
            }

            if (_editSession)
            {
                std::function<void(const ReflectionActionIntent&)> action;
                if (_onActionRequested)
                {
                    action = [this, comp](const auto& intent)
                    {
                        cancelInteraction();
                        if (!_editSession->active())
                        {
                            _onActionRequested(comp, intent);
                        }
                    };
                }
                ReflectionWidget::drawEditIntents(instance, *typeInfo, *_editSession, action);
                Group::popId();
                continue;
            }

            std::vector<ResourceSnapshot> resources;
            for (const auto& property : typeInfo->properties)
            {
                if (property.type == reflection::PropertyType::Resource && property.getter)
                {
                    resources.push_back({&property, resourceValue(property, instance)});
                }
            }

            bool componentChanged = ReflectionWidget::drawProperties(instance, *typeInfo);
            size_t changedResources = 0;
            size_t rejectedResources = 0;
            for (const auto& resource : resources)
            {
                const auto selected = resourceValue(*resource.property, instance);
                if (selected == resource.value)
                {
                    continue;
                }
                ++changedResources;

                if (_onResourceChanged && !_onResourceChanged(
                                              comp.get(), resource.property->name, resource.value, selected))
                {
                    restoreResource(resource, instance);
                    ++rejectedResources;
                }
            }

            // A component containing only rejected Resource changes did
            // not change. Preserve notification for any simultaneous
            // non-resource edit.
            if (componentChanged &&
                !(changedResources > 0 &&
                  rejectedResources == changedResources &&
                  resources.size() == typeInfo->properties.size()))
            {
                changed = true;
            }
            ReflectionWidget::drawActions(instance, *typeInfo);
        }

        Group::popId();
    }

    if (pendingFix && !pendingRemove)
    {
        cancelInteraction();
        if (_editSession && _editSession->active())
        {
            return;
        }
        try
        {
            auto command = pendingFix();
            if (!command)
            {
                *_issueFixFeedback = "The issue solution is no longer available.";
            }
            else if (_onIssueFixRequested)
            {
                _issueFixFeedback->clear();
                _onIssueFixRequested(std::move(command));
            }
            else if (auto* loop = app::MainLoop::current())
            {
                auto retained = std::shared_ptr<app::Command>(std::move(command));
                loop->safeUpdateScene([retained, feedback = _issueFixFeedback, notify = _onChanged]()
                {
                    const auto result = retained->execute();
                    *feedback = result.accepted() ? "" : std::string(result.message);
                    if (result.status == app::CommandStatus::Applied && notify)
                    {
                        notify();
                    }
                });
            }
            else
            {
                *_issueFixFeedback = "A scene command executor is required to apply this solution.";
            }
        }
        catch (const std::exception& error)
        {
            *_issueFixFeedback = error.what();
        }
        catch (...)
        {
            *_issueFixFeedback = "The issue solution could not be prepared.";
        }
    }

    if (pendingRemove)
    {
        cancelInteraction();
        if (_editSession && _editSession->active())
        {
            return;
        }
        if (_onRemoveRequested)
        {
            _onRemoveRequested(pendingRemove);
        }
        else
        {
            // Resource removal runs only after the device is idle.
            auto node = _node->shared_from_this();
            app::MainLoop::current()->safeUpdateScene([node, pendingRemove]()
            {
                node->removeComponent(pendingRemove);
            });
            changed = true;
        }
    }

    if (changed)
    {
        notifyChanged();
    }
}

void ComponentInspector::notifyChanged() const
{
    if (_onChanged)
    {
        _onChanged();
    }
}

}
}
