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
#include <bg2e/ui/JsonValueEditor.hpp>
#include <bg2e/ui/JsonViewer.hpp>
#include <bg2e/ui/ModalDialog.hpp>
#include <bg2e/app/FileDialog.hpp>

#include "LibraryWidgetControls.hpp"

#include <cctype>

namespace bg2e::ui {
struct LibraryEditor::Impl {
    LibraryBrowser browser;
    LibraryMaterialEditor material;
    LibraryResourcesDialog resources;
    JsonValueEditor metadata;
    ModalDialog confirmation;
    std::shared_ptr<db::LibraryEditSession> session;
    std::optional<db::LibraryImportPlan> pendingImport;
    std::optional<db::LibraryRemovalReview> pendingRemoval;
    std::optional<lib::NodeHandle> importParent;
    std::shared_ptr<void> stagingOwner;
    std::function<void()> addFromScene;
    std::string status;
    std::string propertyStatus;
    lib::NodeHandle propertyTarget;
    db::LibraryNodeEdit propertyDraft;
    bool automaticPropertyId = false;

    std::optional<lib::NodeHandle> parent()
    {
        if (const auto* group = browser.currentGroup())
        {
            return session->handle(*group);
        }
        return std::nullopt;
    }

    void report(const db::LibraryEditResult& result)
    {
        status.clear();
        for (const auto& warning : result.warnings)
        {
            status += warning.message + "\n";
        }
    }

    void selectAdded(const db::LibraryEditResult& result)
    {
        report(result);
        browser.clearSelection();
        browser.setSearch({});
        for (const auto& handle : result.added)
        {
            if (const auto* node = handle.get())
            {
                browser.select(*node, true);
            }
        }
    }

    void clearConfirmation()
    {
        pendingImport.reset();
        pendingRemoval.reset();
        importParent.reset();
        stagingOwner.reset();
    }

    void drawConfirmation()
    {
        confirmation.draw([this]
        {
            if (pendingImport)
            {
                ImGui::TextUnformatted("These models have conflicting destination folders:");
                for (const auto& collision : pendingImport->collisions())
                {
                    ImGui::TextWrapped("%s → %s", collision.source.generic_string().c_str(),
                        collision.destinationFolder.generic_string().c_str());
                }
                ImGui::Text("Models available to import: %zu", pendingImport->importCount());
                if (pendingImport->importCount() != 0 && ImGui::Button("Import remaining"))
                {
                    try
                    {
                        selectAdded(session->importModels(importParent, *pendingImport));
                        confirmation.close();
                    }
                    catch (const std::exception& error)
                    {
                        status = error.what();
                    }
                }
            }
            else if (pendingRemoval)
            {
                if (!pendingRemoval->nonemptyGroups.empty())
                {
                    ImGui::TextUnformatted("These groups contain entries and must be kept:");
                    for (const auto& handle : pendingRemoval->nonemptyGroups)
                    {
                        if (const auto* node = handle.get())
                        {
                            ImGui::BulletText("%s", detail::libraryNodeLabel(*node).c_str());
                        }
                    }
                }
                if (!pendingRemoval->removable.empty())
                {
                    ImGui::TextWrapped("Remove %zu catalog entries? This cannot be undone. Their files will remain on disk.",
                        pendingRemoval->removable.size());
                    if (ImGui::Button("Remove Entries"))
                    {
                        try
                        {
                            report(session->removeNodes(pendingRemoval->removable));
                            browser.clearSelection();
                            confirmation.close();
                        }
                        catch (const std::exception& error)
                        {
                            status = error.what();
                        }
                    }
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                confirmation.close();
            }
            if (!status.empty())
            {
                ImGui::TextWrapped("%s", status.c_str());
            }
        });
        if (!confirmation.isOpen())
        {
            clearConfirmation();
        }
    }
};

LibraryEditor::LibraryEditor() : _impl(std::make_unique<Impl>())
{
    _impl->metadata.setTitle("Edit Metadata");
    _impl->browser.setShowHidden(true);
}

LibraryEditor::~LibraryEditor() = default;

void LibraryEditor::setSession(std::shared_ptr<db::LibraryEditSession> session)
{
    if (_impl->session != session)
    {
        _impl->resources.close();
        _impl->metadata.close();
        _impl->confirmation.close();
        _impl->clearConfirmation();
        _impl->material.setTarget({}, {});
        _impl->propertyTarget = {};
        _impl->propertyDraft = {};
        _impl->automaticPropertyId = false;
        _impl->propertyStatus.clear();
        _impl->session = std::move(session);
        _impl->status.clear();
        if (_impl->session)
        {
            _impl->browser.setLibrary(
                std::shared_ptr<const lib::Library>(_impl->session, &_impl->session->library()),
                _impl->session->path());
            for (const auto& warning : _impl->session->loadWarnings())
            {
                _impl->status += warning.message + "\n";
            }
        }
        else
        {
            _impl->browser.setLibrary({});
        }
    }
}

LibraryBrowser& LibraryEditor::browser()
{
    return _impl->browser;
}

LibraryMaterialEditor& LibraryEditor::materialEditor()
{
    return _impl->material;
}

void LibraryEditor::onAddFromScene(std::function<void()> callback)
{
    _impl->addFromScene = std::move(callback);
}

void LibraryEditor::importModels(const std::vector<db::LibraryModelImport>& models, std::shared_ptr<void> stagingOwner)
{
    if (!_impl->session || models.empty() || _impl->resources.isOpen() || _impl->confirmation.isOpen() ||
        _impl->metadata.isOpen())
    {
        return;
    }
    try
    {
        auto plan = _impl->session->planImport(models);
        const auto parent = _impl->parent();
        if (plan.collisions().empty())
        {
            _impl->selectAdded(_impl->session->importModels(parent, plan));
        }
        else
        {
            _impl->status.clear();
            _impl->importParent = parent;
            _impl->pendingImport = std::move(plan);
            _impl->stagingOwner = std::move(stagingOwner);
            _impl->confirmation.setTitle("Import Library Models");
            _impl->confirmation.open();
        }
    }
    catch (const std::exception& error)
    {
        _impl->status = error.what();
    }
}

void LibraryEditor::openResources()
{
    if (_impl->session && !_impl->confirmation.isOpen() && !_impl->metadata.isOpen())
    {
        try
        {
            _impl->resources.open(_impl->session, _impl->parent());
        }
        catch (const std::exception& error)
        {
            _impl->status = error.what();
        }
    }
}

bool LibraryEditor::hasOpenDialog() const
{
    return _impl->metadata.isOpen() || _impl->confirmation.isOpen() || _impl->resources.isOpen();
}

void LibraryEditor::drawBrowser(UserInterface& ui)
{
    ImGui::PushID(this);
    ImGui::BeginDisabled(_impl->resources.isOpen());
    const auto editMenu = [this]
    {
        try
        {
            if (ImGui::MenuItem("New Group"))
            {
                db::LibraryNodeEdit edit;
                edit.name = "New group";
                _impl->selectAdded(_impl->session->createGroup(_impl->parent(), edit));
            }
            if (ImGui::MenuItem("New Material"))
            {
                db::LibraryNodeEdit edit;
                edit.name = "New material";
                _impl->selectAdded(_impl->session->createMaterial(_impl->parent(),
                    edit, _impl->material.newMaterialModifier()));
            }
            if (ImGui::MenuItem("Import BG2"))
            {
                std::vector<db::LibraryModelImport> models;
                for (const auto& path : app::FileDialog::getOpenFilePaths({{"BG2 models", "bg2"}}))
                {
                    models.push_back({path, {}});
                }
                importModels(models);
            }
            if (_impl->addFromScene)
            {
                if (ImGui::MenuItem("Add From Scene"))
                {
                    const auto callback = _impl->addFromScene;
                    callback();
                }
            }
            const auto selected = _impl->browser.selection();
            if (!selected.empty())
            {
                if (ImGui::MenuItem("Remove"))
                {
                    std::vector<lib::NodeHandle> handles;
                    for (const auto* node : selected)
                    {
                        handles.push_back(_impl->session->handle(*node));
                    }
                    _impl->status.clear();
                    _impl->pendingRemoval = _impl->session->reviewRemoval(handles);
                    _impl->confirmation.setTitle("Remove Library Entries");
                    _impl->confirmation.open();
                }
            }
        }
        catch (const std::exception& error)
        {
            _impl->status = error.what();
        }
    };
    _impl->browser.draw(ui, _impl->session ? std::function<void()>(editMenu) : std::function<void()>{},
        _impl->status);
    ImGui::EndDisabled();
    ImGui::PopID();
}

void LibraryEditor::drawProperties()
{
    if (!_impl->session)
    {
        ImGui::TextUnformatted("Open a library to edit its properties.");
        return;
    }
    const auto selected = _impl->browser.selection();
    const auto* node = selected.empty() ? _impl->browser.currentGroup() : selected.front();
    if (!node || selected.size() > 1)
    {
        ImGui::TextUnformatted(node ? "Select one entry to edit its properties." : "No entry selected.");
        return;
    }
    ImGui::PushID(node);
    ImGui::BeginDisabled(_impl->resources.isOpen());
    try
    {
        if (_impl->propertyTarget.get() != node)
        {
            _impl->propertyTarget = _impl->session->handle(*node);
            _impl->propertyDraft = {};
            _impl->automaticPropertyId = false;
            _impl->propertyStatus.clear();
        }
        const auto target = _impl->propertyTarget;
        auto& edit = _impl->propertyDraft;
        const auto text = [](const char* label, const std::string& persisted, std::optional<std::string>& change)
        {
            auto value = change.value_or(persisted);
            if (!detail::editString(label, value))
            {
                return false;
            }
            if (value == persisted)
            {
                change.reset();
            }
            else
            {
                change = std::move(value);
            }
            return true;
        };
        ImGui::SeparatorText("Identity");
        if (text("Name", node->name(), edit.name) &&
            (_impl->automaticPropertyId || edit.id.value_or(node->id()).empty()))
        {
            auto id = edit.name.value_or(node->name());
            for (auto& ch : id)
            {
                ch = ch == ' ' ? '_' : static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            }
            if (id == node->id())
            {
                edit.id.reset();
            }
            else
            {
                edit.id = std::move(id);
            }
            _impl->automaticPropertyId = true;
        }
        if (text("ID", node->id(), edit.id))
        {
            _impl->automaticPropertyId = false;
        }
        text("UUID", node->uuid(), edit.uuid);

        ImGui::SeparatorText("Appearance");
        bool hidden = edit.hidden.value_or(node->hidden());
        if (ImGui::Checkbox("Hidden", &hidden))
        {
            edit.hidden = hidden == node->hidden() ? std::nullopt : std::optional<bool>(hidden);
        }
        const auto icon = edit.icon.value_or(node->icon());
        if (!icon.path().empty())
        {
            ImGui::TextWrapped("Icon: %s%s", icon.path().generic_string().c_str(),
                icon.status() == lib::ResourceStatus::Broken ? " (missing)" : "");
            if (ImGui::Button("Clear Icon"))
            {
                edit.icon = lib::ResourceReference{};
            }
            ImGui::SameLine();
        }
        if (ImGui::Button("Choose Icon"))
        {
            const auto path = app::FileDialog::getOpenFilePath(app::FileDialog::imageFilters);
            if (!path.empty())
            {
                edit.icon = lib::ResourceReference(path);
            }
        }

        ImGui::SeparatorText("Metadata");
        JsonViewer::draw("##metadata-viewer", node->metadata().get());
        if (ImGui::Button("Edit Metadata"))
        {
            _impl->metadata.open(node->metadata(), [this, target](auto value)
            {
                db::LibraryNodeEdit edit;
                edit.metadata = std::move(value);
                _impl->report(_impl->session->updateNode(target, edit));
            });
        }

        ImGui::SeparatorText("Save Properties");
        const bool dirty = edit.id || edit.uuid || edit.name || edit.hidden || edit.icon;
        ImGui::TextWrapped("%s", dirty ? "Unapplied changes. Apply & Save writes them to the library."
                                       : "No unapplied changes.");
        ImGui::BeginDisabled(!dirty);
        const bool apply = ImGui::Button("Apply & Save");
        ImGui::SameLine();
        const bool revert = ImGui::Button("Revert");
        ImGui::EndDisabled();
        if (apply)
        {
            const auto result = _impl->session->updateNode(target, edit);
            _impl->propertyStatus.clear();
            for (const auto& warning : result.warnings)
            {
                _impl->propertyStatus += warning.message + "\n";
            }
        }
        if (apply || revert)
        {
            edit = {};
            _impl->automaticPropertyId = false;
            if (revert)
            {
                _impl->propertyStatus.clear();
            }
        }
    }
    catch (const std::exception& error)
    {
        _impl->propertyStatus = error.what();
    }
    ImGui::EndDisabled();
    if (!_impl->propertyStatus.empty())
    {
        ImGui::TextWrapped("%s", _impl->propertyStatus.c_str());
    }
    ImGui::PopID();
}

void LibraryEditor::drawMaterial()
{
    const auto selected = _impl->browser.selection();
    const auto* node = selected.size() == 1 ? selected.front() : nullptr;
    if (_impl->session && dynamic_cast<const lib::MaterialNode*>(node))
    {
        _impl->material.setTarget(_impl->session, _impl->session->handle(*node));
    }
    else
    {
        _impl->material.setTarget({}, {});
    }
    ImGui::BeginDisabled(_impl->resources.isOpen());
    _impl->material.draw();
    ImGui::EndDisabled();
}

void LibraryEditor::drawDialogs()
{
    _impl->metadata.draw();
    _impl->drawConfirmation();
    _impl->resources.draw();
}

}
