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
#include <bg2e/ui/ModalDialog.hpp>
#include <bg2e/ui/UserInterface.hpp>
#include <bg2e/db/LibraryResourceManager.hpp>

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <future>
#include <set>

namespace bg2e::ui {
namespace {
bool isBg2(const std::filesystem::path& path)
{
    auto extension = path.extension().string();
    for (auto& ch : extension)
    {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return extension == ".bg2";
}
}

struct LibraryResourcesDialog::Impl {
    ModalDialog dialog;
    ModalDialog confirmation;
    std::shared_ptr<db::LibraryEditSession> session;
    std::optional<lib::NodeHandle> parent;
    std::optional<db::LibraryResourceAnalysis> analysis;
    std::optional<db::LibraryCleanupPlan> cleanup;
    std::future<db::LibraryResourceAnalysis> scan;
    std::set<std::filesystem::path> selected;
    std::string status;

    void refresh()
    {
        const auto path = session->path();
        scan = std::async(std::launch::async, [path, shared = bool(session->snapshot())]
        {
            return shared ? db::LibraryResourceManager::analyzeShared(path) : db::LibraryResourceManager::analyze(path);
        });
        analysis.reset();
        selected.clear();
        dialog.setBusy(true);
    }

    void drawRows()
    {
        std::optional<std::filesystem::path> recover;
        if (ImGui::BeginChild("##resources", {0, -ImGui::GetFrameHeightWithSpacing()}, ImGuiChildFlags_Borders))
        {
            if (analysis->sharedCatalog)
            {
                ImGui::TextWrapped("Plugins can look up IDs dynamically. Entries without known callers stay registered.");
                if (ImGui::CollapsingHeader("Entries without known scene or prefab callers"))
                {
                    for (const auto& id : analysis->entriesWithoutKnownCallers)
                    {
                        ImGui::TextUnformatted(id.c_str());
                    }
                }
            }
            if (!analysis->cleanupBlocked && ImGui::CollapsingHeader("Unused physical files", ImGuiTreeNodeFlags_DefaultOpen))
            {
                if (analysis->unusedFiles.empty())
                {
                    ImGui::TextUnformatted("No unused files.");
                }
                else if (ImGui::Button("Select all unused files"))
                {
                    for (const auto& file : analysis->unusedFiles)
                    {
                        selected.insert(file.path);
                    }
                }
                for (const auto& file : analysis->unusedFiles)
                {
                    const auto path = file.path.generic_string();
                    ImGui::PushID(path.c_str());
                    bool checked = selected.contains(file.path);
                    if (ImGui::Checkbox("##delete", &checked))
                    {
                        if (checked)
                        {
                            selected.insert(file.path);
                        }
                        else
                        {
                            selected.erase(file.path);
                        }
                    }
                    ImGui::SameLine();
                    if (isBg2(file.path))
                    {
                        if (ImGui::SmallButton("Recover"))
                        {
                            recover = file.path;
                        }
                        ImGui::SameLine();
                    }
                    ImGui::TextUnformatted(path.c_str());
                    ImGui::PopID();
                }
            }
            if (!analysis->missingResources.empty() && ImGui::CollapsingHeader("Missing references"))
            {
                for (const auto& path : analysis->missingResources)
                {
                    ImGui::TextUnformatted(path.generic_string().c_str());
                }
            }
            if (ImGui::CollapsingHeader("Referenced files"))
            {
                for (const auto& path : analysis->resources)
                {
                    ImGui::TextUnformatted(path.generic_string().c_str());
                }
            }
            if (!analysis->warnings.empty() && ImGui::CollapsingHeader("Warnings", ImGuiTreeNodeFlags_DefaultOpen))
            {
                for (const auto& warning : analysis->warnings)
                {
                    ImGui::TextWrapped("%s", warning.c_str());
                }
            }
        }
        ImGui::EndChild();
        if (recover)
        {
            try
            {
                const auto result = session->recoverModel(parent, *recover);
                status = "Recovered " + recover->generic_string();
                for (const auto& warning : result.warnings)
                {
                    status += "\n" + warning.message;
                }
                refresh();
            }
            catch (const std::exception& error)
            {
                status = error.what();
            }
        }
    }

    void drawContent()
    {
        if (!status.empty())
        {
            ImGui::TextWrapped("%s", status.c_str());
        }
        if (analysis)
        {
            drawRows();
            ImGui::BeginDisabled(selected.empty());
            const bool review = ImGui::Button("Delete selected files");
            ImGui::EndDisabled();
            if (review && analysis)
            {
                try
                {
                    cleanup = db::LibraryResourceManager::createCleanupPlan(*analysis,
                        {selected.begin(), selected.end()});
                    confirmation.open();
                }
                catch (const std::exception& error)
                {
                    status = error.what();
                }
            }
            ImGui::SameLine();
        }
        if (ImGui::Button("Refresh"))
        {
            try
            {
                refresh();
                status.clear();
            }
            catch (const std::exception& error)
            {
                status = error.what();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Close"))
        {
            dialog.close();
        }
        confirmation.draw([this]
        {
            ImGui::TextUnformatted("Permanently delete the selected files? This cannot be undone.");
            if (ImGui::BeginChild("##cleanup-selection", {0, -ImGui::GetFrameHeightWithSpacing()}, ImGuiChildFlags_Borders))
            {
                for (const auto& path : cleanup->selectedFiles())
                {
                    ImGui::TextUnformatted(path.generic_string().c_str());
                }
            }
            ImGui::EndChild();
            if (ImGui::Button("Delete Files"))
            {
                try
                {
                    const auto result = db::LibraryResourceManager::executeCleanup(*cleanup);
                    status = "Files deleted: " + std::to_string(result.deleted.size());
                    for (const auto& error : result.errors)
                    {
                        status += "\n" + error;
                    }
                    refresh();
                }
                catch (const std::exception& error)
                {
                    status = error.what();
                }
                confirmation.close();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                confirmation.close();
            }
        });
    }
};

LibraryResourcesDialog::LibraryResourcesDialog() : _impl(std::make_unique<Impl>())
{
    _impl->dialog.setTitle("Library Resources");
    _impl->confirmation.setTitle("Delete Library Files");
}

LibraryResourcesDialog::~LibraryResourcesDialog() = default;

void LibraryResourcesDialog::open(std::shared_ptr<db::LibraryEditSession> session,
    std::optional<lib::NodeHandle> parent)
{
    if (!session || isOpen())
    {
        return;
    }
    _impl->session = std::move(session);
    _impl->parent = std::move(parent);
    _impl->status.clear();
    const auto scale = UserInterface::getScale();
    _impl->dialog.setSize(int(700 * scale), int(540 * scale));
    _impl->confirmation.setSize(int(510 * scale), int(280 * scale));
    _impl->refresh();
    _impl->dialog.open();
}

void LibraryResourcesDialog::close()
{
    _impl->confirmation.close();
    _impl->dialog.close();
    _impl->scan = {};
    _impl->session.reset();
}

bool LibraryResourcesDialog::isOpen() const
{
    return _impl->dialog.isOpen();
}

void LibraryResourcesDialog::draw()
{
    if (!isOpen())
    {
        return;
    }
    if (_impl->scan.valid() && _impl->scan.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            _impl->analysis = _impl->scan.get();
        }
        catch (const std::exception& error)
        {
            _impl->status = error.what();
        }
        _impl->dialog.setBusy(false);
    }
    _impl->dialog.draw([this]
    {
        _impl->drawContent();
    });
    if (!isOpen())
    {
        close();
    }
}

}
