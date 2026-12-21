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

#include <bg2e/ui/LibraryWidgets.hpp>
#include <bg2e/ui/UserInterface.hpp>
#include <bg2e/utils/MaterialModifierDraft.hpp>
#include <bg2e/app/FileDialog.hpp>
#include <bg2e/base/PlatformTools.hpp>

#include "LibraryWidgetControls.hpp"
#include "detail/IconWidgets.hpp"

#include <algorithm>
#include <cctype>
#include <array>

namespace bg2e::ui {
namespace {
using namespace lib;

struct Location {
    bool found = false;
    const GroupNode* parent = nullptr;
};

Location locate(const NodeList& list, const Node* target, const GroupNode* parent = nullptr)
{
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto& node = list.at(i);
        if (&node == target)
        {
            return {true, parent};
        }
        if (const auto* group = dynamic_cast<const GroupNode*>(&node))
        {
            if (const auto result = locate(group->children(), target, group); result.found)
            {
                return result;
            }
        }
    }
    return {};
}

std::string lower(std::string text)
{
    for (auto& ch : text)
    {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

void collect(const NodeList& list, const std::string& query, bool showHidden, std::vector<const Node*>& result)
{
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto& node = list.at(i);
        if (query.empty())
        {
            if (showHidden || !node.hidden())
            {
                result.push_back(&node);
            }
            continue;
        }
        if (lower(node.name()).find(query) != std::string::npos || lower(node.id()).find(query) != std::string::npos || lower(node.uuid()).find(query) != std::string::npos)
        {
            result.push_back(&node);
        }
        if (const auto* group = dynamic_cast<const GroupNode*>(&node))
        {
            collect(group->children(), query, showHidden, result);
        }
    }
}

std::string brokenResources(const Node& node)
{
    std::string result;
    const auto add = [&](const ResourceReference& ref)
    {
        if (ref.status() == ResourceStatus::Broken)
        {
            result += "Missing: " + ref.path().generic_string() + "\n";
        }
    };
    add(node.icon());
    if (const auto* model = dynamic_cast<const ModelNode*>(&node))
    {
        add(model->file());
    }
    if (const auto* material = dynamic_cast<const MaterialNode*>(&node))
    {
        for (const auto& field : utils::MaterialModifierDraft::fields())
        {
            if (const auto* ref = material->textureReference(field.name))
            {
                add(*ref);
            }
        }
    }
    return result;
}

void paintDefaultIcon(NodeType type, ImVec2 p, float size)
{
    auto* list = ImGui::GetWindowDrawList();
    const auto color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    const auto point = [p, size](float x, float y)
    {
        return ImVec2(p.x + x * size, p.y + y * size);
    };
    if (type == NodeType::Group)
    {
        list->AddRect(point(.12f, .32f), point(.88f, .78f), color, 2.0f);
        list->AddLine(point(.15f, .23f), point(.45f, .23f), color);
    }
    else if (type == NodeType::Model)
    {
        list->AddQuad(point(.5f, .14f), point(.85f, .39f), point(.5f, .64f), point(.15f, .39f), color);
        list->AddPolyline(std::array{point(.15f, .39f), point(.15f, .68f), point(.5f, .88f),
            point(.85f, .68f), point(.85f, .39f)}.data(), 5, color, 0, 1.0f);
        list->AddLine(point(.5f, .64f), point(.5f, .88f), color);
    }
    else
    {
        list->AddCircle(point(.5f, .5f), size * .34f, color);
        list->AddCircleFilled(point(.4f, .39f), size * .10f, color);
    }
}

}

struct LibraryBrowser::Impl {
    std::shared_ptr<const Library> library;
    std::filesystem::path sourcePath;
    const GroupNode* group = nullptr;
    std::vector<const Node*> selected;
    std::string search;
    std::string error;
    int iconZoom = 3;
    bool showHidden = false;
    bool scrollToTop = false;
    std::function<void(const std::filesystem::path&)> open;
    std::function<void(const ModelNode&)> insert;
    std::function<void(const MaterialNode&)> apply;

    void paintNodeIcon(UserInterface& ui, const Node& node, ImVec2 position, float size)
    {
        const auto path = node.icon().resolvedPath();
        if (!path.empty() && ui.initialized())
        {
            try
            {
                const auto icon = ui.icons().load(path);
                if (icon && icon->valid() && !icon->isFallback())
                {
                    detail::paintIcon(*icon, position.x, position.y, size, base::Color::White());
                    return;
                }
            }
            catch (const std::exception& failure)
            {
                error = failure.what();
            }
        }
        paintDefaultIcon(node.type(), position, size);
    }

    Location location(const Node* node) const
    {
        return library && node ? locate(library->root(), node) : Location{};
    }
};

LibraryBrowser::LibraryBrowser() : _impl(std::make_unique<Impl>())
{
}

LibraryBrowser::~LibraryBrowser() = default;

void LibraryBrowser::setLibrary(std::shared_ptr<const Library> library)
{
    setLibrary(std::move(library), {});
}

void LibraryBrowser::setLibrary(std::shared_ptr<const Library> library, std::filesystem::path sourcePath)
{
    _impl->sourcePath = library ? std::move(sourcePath) : std::filesystem::path{};
    if (_impl->library != library)
    {
        _impl->library = std::move(library);
        setCurrentGroup(nullptr);
        _impl->error.clear();
    }
}

void LibraryBrowser::setShowHidden(bool show)
{
    if (_impl->showHidden != show)
    {
        _impl->showHidden = show;
        if (_impl->search.empty())
        {
            clearSelection();
        }
    }
}

void LibraryBrowser::setSearch(std::string search)
{
    if (_impl->search != search)
    {
        _impl->search = std::move(search);
        _impl->scrollToTop = true;
        clearSelection();
    }
}

bool LibraryBrowser::setCurrentGroup(const GroupNode* group)
{
    if (group && !_impl->location(group).found)
    {
        return false;
    }
    _impl->group = group;
    _impl->scrollToTop = true;
    _impl->search.clear();
    clearSelection();
    return true;
}

const GroupNode* LibraryBrowser::currentGroup() const
{
    return _impl->location(_impl->group).found ? _impl->group : nullptr;
}

bool LibraryBrowser::select(const Node& node, bool extend)
{
    const auto target = _impl->location(&node);
    if (!target.found || (_impl->search.empty() && target.parent != currentGroup()))
    {
        return false;
    }
    auto selected = selection();
    if (!extend || (!selected.empty() && _impl->location(selected.front()).parent != target.parent))
    {
        selected.clear();
    }
    const auto existing = std::ranges::find(selected, &node);
    if (existing == selected.end())
    {
        selected.push_back(&node);
    }
    else
    {
        selected.erase(existing);
    }
    _impl->selected = std::move(selected);
    return true;
}

void LibraryBrowser::clearSelection()
{
    _impl->selected.clear();
}

std::vector<const Node*> LibraryBrowser::selection() const
{
    std::vector<const Node*> result;
    for (const auto* node : _impl->selected)
    {
        if (_impl->location(node).found)
        {
            result.push_back(node);
        }
    }
    return result;
}

std::vector<const Node*> LibraryBrowser::visibleNodes() const
{
    std::vector<const Node*> result;
    if (_impl->library)
    {
        const auto* group = currentGroup();
        const auto query = lower(_impl->search);
        const auto& list = group && query.empty() ? group->children() : _impl->library->root();
        collect(list, query, _impl->showHidden, result);
    }
    return result;
}

void LibraryBrowser::onOpenLibrary(std::function<void(const std::filesystem::path&)> callback)
{
    _impl->open = std::move(callback);
}

void LibraryBrowser::onInsertModel(std::function<void(const ModelNode&)> callback)
{
    _impl->insert = std::move(callback);
}

void LibraryBrowser::onApplyMaterial(std::function<void(const MaterialNode&)> callback)
{
    _impl->apply = std::move(callback);
}

void LibraryBrowser::draw(UserInterface& ui)
{
    draw(ui, {}, {});
}

void LibraryBrowser::draw(UserInterface& ui, const std::function<void()>& editMenu, const std::string& status)
{
    ImGui::PushID(this);
    try
    {
        const auto catalog = _impl->library;
        constexpr const char* revealLabel = "Show Library File";
        const bool canReveal = catalog && !_impl->sourcePath.empty() && base::PlatformTools::isFileManagerAvailable();
        const auto selected = selection();
        const auto* group = currentGroup();
        const Node* activate = nullptr;
        const char* selectionAction = nullptr;
        if (selected.size() == 1)
        {
            if (_impl->insert && selected.front()->type() == NodeType::Model)
            {
                selectionAction = "Insert Model";
            }
            else if (_impl->apply && selected.front()->type() == NodeType::Material)
            {
                selectionAction = "Apply Material";
            }
        }

        const auto& style = ImGui::GetStyle();
        const auto buttonWidth = [&](const char* label)
        {
            return ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f + style.ItemSpacing.x;
        };
        const float editWidth = editMenu ? buttonWidth("Edit") : 0.0f;
        const float searchMinimum = ImGui::CalcTextSize("Search entries").x + style.FramePadding.x * 2.0f;
        const float hiddenWidth = buttonWidth("Show Hidden") + ImGui::GetFrameHeight() + style.ItemInnerSpacing.x;
        constexpr std::array zoomLabels{"16 px", "32 px", "48 px", "64 px", "96 px", "128 px", "256 px"};
        constexpr std::array zoomSizes{16.0f, 32.0f, 48.0f, 64.0f, 96.0f, 128.0f, 256.0f};
        const float zoomWidth = buttonWidth(zoomLabels.back()) + ImGui::GetFrameHeight() + style.ItemInnerSpacing.x;
        const float expandedWidth = searchMinimum + editWidth + hiddenWidth + zoomWidth +
            (_impl->open ? buttonWidth("Open Library") : 0.0f) + (group ? buttonWidth("Up") : 0.0f) +
            (selectionAction ? buttonWidth(selectionAction) : 0.0f) +
            (canReveal ? buttonWidth(revealLabel) : 0.0f);
        const bool compact = catalog && ImGui::GetContentRegionAvail().x < expandedWidth;
        bool open = false;
        bool reveal = false;
        bool up = false;
        auto showHidden = _impl->showHidden;
        bool hasControl = false;
        const auto nextControl = [&]
        {
            if (hasControl)
            {
                ImGui::SameLine();
            }
            hasControl = true;
        };

        if (compact)
        {
            nextControl();
            if (ImGui::Button("Library"))
            {
                ImGui::OpenPopup("##navigation");
            }
            if (ImGui::BeginPopup("##navigation"))
            {
                if (_impl->open)
                {
                    open = ImGui::MenuItem("Open Library");
                }
                if (canReveal)
                {
                    reveal = ImGui::MenuItem(revealLabel);
                }
                if (group)
                {
                    ImGui::TextUnformatted(detail::libraryNodeLabel(*group).c_str());
                    up = ImGui::MenuItem("Up");
                }
                ImGui::MenuItem("Show Hidden", nullptr, &showHidden);
                if (selectionAction && ImGui::MenuItem(selectionAction))
                {
                    activate = selected.front();
                }
                ImGui::EndPopup();
            }
        }
        else
        {
            if (_impl->open)
            {
                nextControl();
                open = ImGui::Button("Open Library");
            }
            if (canReveal)
            {
                nextControl();
                reveal = ImGui::Button(revealLabel);
            }
        }
        if (catalog)
        {
            nextControl();
            ImGui::SetNextItemWidth(zoomWidth - style.ItemSpacing.x);
            ImGui::Combo("##zoom", &_impl->iconZoom, zoomLabels.data(), static_cast<int>(zoomLabels.size()));
            ImGui::SetItemTooltip("Icon size");
        }
        if (!compact)
        {
            if (group)
            {
                nextControl();
                up = ImGui::Button("Up");
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("Current group: %s", detail::libraryNodeLabel(*group).c_str());
                }
            }
            if (catalog)
            {
                nextControl();
                ImGui::Checkbox("Show Hidden", &showHidden);
            }
            if (selectionAction)
            {
                nextControl();
                if (ImGui::Button(selectionAction))
                {
                    activate = selected.front();
                }
            }
        }
        if (editMenu)
        {
            nextControl();
            if (ImGui::Button("Edit"))
            {
                ImGui::OpenPopup("##edit");
            }
            if (ImGui::BeginPopup("##edit"))
            {
                editMenu();
                ImGui::EndPopup();
            }
        }
        if (open)
        {
            const auto path = app::FileDialog::getOpenFilePath({{"Libraries", "json"}});
            if (!path.empty())
            {
                const auto callback = _impl->open;
                callback(path);
            }
        }
        if (reveal)
        {
            _impl->error = base::PlatformTools::revealInFileManager(_impl->sourcePath)
                ? "" : "Could not show the library file in the file manager.";
        }
        if (up)
        {
            setCurrentGroup(_impl->location(group).parent);
        }
        setShowHidden(showHidden);
        if (_impl->library)
        {
            nextControl();
            ImGui::SetNextItemWidth(std::max(1.0f, ImGui::GetContentRegionAvail().x));
            auto search = _impl->search;
            if (detail::editString("##search", search, "Search"))
            {
                setSearch(std::move(search));
            }
        }

        if (_impl->scrollToTop)
        {
            ImGui::SetNextWindowScroll(ImVec2(0, 0));
            _impl->scrollToTop = false;
        }
        {
            struct ChildScope {
                ~ChildScope() { ImGui::EndChild(); }
            };
            const bool visible = ImGui::BeginChild("##library-entries");
            const ChildScope child;
            if (visible)
            {
                if (!status.empty())
                {
                    ImGui::TextWrapped("%s", status.c_str());
                }
                if (!_impl->error.empty())
                {
                    ImGui::TextWrapped("%s", _impl->error.c_str());
                }
                const auto nodes = visibleNodes();
                const auto isSelected = [&](const Node* node)
                {
                    return std::ranges::find(selected, node) != selected.end();
                };
                const auto click = [&](const Node* node)
                {
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    {
                        activate = node;
                    }
                    else
                    {
                        select(*node, ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeySuper);
                    }
                };

                std::array<std::vector<const Node*>, 3> sections;
                for (const auto* node : nodes)
                {
                    sections[static_cast<std::size_t>(node->type())].push_back(node);
                }
                constexpr std::array sectionLabels{"Groups", "3D Models", "Materials"};
                const bool mixed = std::ranges::count_if(sections, [](const auto& section)
                {
                    return !section.empty();
                }) > 1;
                const auto lineHeight = ImGui::GetTextLineHeight();
                const float scale = std::max(1.0f, UserInterface::getScale());
                const float iconSize = zoomSizes[_impl->iconZoom] * scale;
                const float padding = style.FramePadding.x;
                const float topPadding = style.FramePadding.y;
                const float gap = style.ItemSpacing.x;
                const float minimumWidth = iconSize + padding * 2.0f;
                const float preferredWidth = std::max(minimumWidth, iconSize + 36.0f * scale);
                const float width = std::max(minimumWidth, ImGui::GetContentRegionAvail().x);
                const auto columns = std::max(1, static_cast<int>((width + gap) / (preferredWidth + gap)));
                const float tileWidth = (width - gap * (columns - 1)) / columns;
                const float tileHeight = iconSize + topPadding * 2.0f + lineHeight * 2.0f + style.ItemInnerSpacing.y;
                for (std::size_t sectionIndex = 0; sectionIndex < sections.size(); ++sectionIndex)
                {
                    const auto& section = sections[sectionIndex];
                    if (section.empty())
                    {
                        continue;
                    }
                    if (mixed)
                    {
                        ImGui::SeparatorText(sectionLabels[sectionIndex]);
                    }
                    for (std::size_t index = 0; index < section.size(); ++index)
                    {
                        const auto* node = section[index];
                        if (index % columns != 0)
                        {
                            ImGui::SameLine();
                        }
                        ImGui::PushID(node);
                        const auto position = ImGui::GetCursorScreenPos();
                        if (ImGui::Selectable("##entry", isSelected(node), ImGuiSelectableFlags_AllowDoubleClick,
                                ImVec2(tileWidth, tileHeight)))
                        {
                            click(node);
                        }
                        if (ImGui::IsItemVisible())
                        {
                            const auto warnings = brokenResources(*node);
                            auto label = detail::libraryNodeLabel(*node);
                            std::replace(label.begin(), label.end(), '\n', ' ');
                            const ImVec2 icon(position.x + (tileWidth - iconSize) * 0.5f, position.y + topPadding);
                            auto* draw = ImGui::GetWindowDrawList();
                            draw->AddRectFilled(icon, ImVec2(icon.x + iconSize, icon.y + iconSize),
                                ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
                            _impl->paintNodeIcon(ui, *node, icon, iconSize);

                            const float labelY = icon.y + iconSize + style.ItemInnerSpacing.y;
                            const float labelWidth = ImGui::CalcTextSize(label.c_str()).x;
                            const float labelX = position.x + std::max(padding, (tileWidth - labelWidth) * 0.5f);
                            draw->PushClipRect(ImVec2(position.x + padding, labelY),
                                ImVec2(position.x + tileWidth - padding, position.y + tileHeight), true);
                            draw->AddText(ImVec2(labelX, labelY), ImGui::GetColorU32(ImGuiCol_Text), label.c_str());
                            if (!warnings.empty())
                            {
                                draw->AddText(ImVec2(position.x + padding, labelY + lineHeight),
                                    ImGui::GetColorU32(ImGuiCol_TextDisabled), "Missing resources");
                            }
                            draw->PopClipRect();
                            if (ImGui::IsItemHovered())
                            {
                                ImGui::SetTooltip("%s%s%s", label.c_str(), warnings.empty() ? "" : "\n", warnings.c_str());
                            }
                        }
                        if (!editMenu && ImGui::BeginPopupContextItem("##library-path"))
                        {
                            const auto path = catalog->idPath(*node);
                            if (ImGui::MenuItem("Copy Library Path", nullptr, false, !path.empty()))
                            {
                                ImGui::SetClipboardText(path.c_str());
                            }
                            if (path.empty())
                            {
                                ImGui::TextDisabled("Missing, invalid or ambiguous ID path");
                            }
                            ImGui::EndPopup();
                        }
                        ImGui::PopID();
                    }
                }
            }
        }
        if (activate)
        {
            if (const auto* next = dynamic_cast<const GroupNode*>(activate))
            {
                setCurrentGroup(next);
            }
            else
            {
                select(*activate);
                if (const auto* model = dynamic_cast<const ModelNode*>(activate); model && _impl->insert)
                {
                    const auto callback = _impl->insert;
                    callback(*model);
                }
                else if (const auto* material = dynamic_cast<const MaterialNode*>(activate); material && _impl->apply)
                {
                    const auto callback = _impl->apply;
                    callback(*material);
                }
            }
        }
    }
    catch (const std::exception& error)
    {
        _impl->error = error.what();
    }
    ImGui::PopID();
}

}
