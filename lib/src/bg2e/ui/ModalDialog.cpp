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

#include <bg2e/ui/ModalDialog.hpp>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <atomic>

namespace bg2e::ui {
namespace {
std::atomic_uint64_t nextDialogId{0};
}

struct ModalDialog::Impl {
    const std::string id = "###bg2e-modal-" + std::to_string(++nextDialogId);
    std::string title = "Dialog";
    ImGuiContext* context = nullptr;
    ImGuiID popup = 0;
    int width = 0;
    int height = 0;
    bool open = false;
    bool pending = false;
    bool busy = false;
};

ModalDialog::ModalDialog() : _impl(std::make_unique<Impl>())
{
}

ModalDialog::~ModalDialog()
{
    close();
}

void ModalDialog::setTitle(const std::string& title)
{
    _impl->title = title;
}

void ModalDialog::setSize(int width, int height)
{
    _impl->width = width;
    _impl->height = height;
}

void ModalDialog::setBusy(bool busy)
{
    _impl->busy = busy;
}

bool ModalDialog::isBusy() const
{
    return _impl->busy;
}

void ModalDialog::open()
{
    if (!_impl->open)
    {
        _impl->open = true;
        _impl->pending = true;
    }
}

void ModalDialog::close()
{
    _impl->open = false;
    _impl->pending = false;
    const auto context = ImGui::GetCurrentContext();
    if (context && context == _impl->context && _impl->popup != 0)
    {
        for (int index = 0; index < context->OpenPopupStack.Size; ++index)
        {
            if (context->OpenPopupStack[index].PopupId == _impl->popup)
            {
                ImGui::ClosePopupToLevel(index, true);
                break;
            }
        }
    }
    _impl->context = nullptr;
    _impl->popup = 0;
}

bool ModalDialog::isOpen() const
{
    return _impl->open;
}

void ModalDialog::draw(const std::function<void()>& content)
{
    auto* context = ImGui::GetCurrentContext();
    if (!_impl->open || !context || !context->WithinFrameScope)
    {
        return;
    }
    if (context != _impl->context)
    {
        _impl->context = context;
        _impl->pending = true;
    }

    // Use a stable scope so hosts can move the dialog between panels.
    ImGui::PushOverrideID(ImHashStr("bg2e::ui::ModalDialog"));
    const auto label = _impl->title + _impl->id;
    _impl->popup = ImGui::GetID(label.c_str());
    if (_impl->pending)
    {
        ImGui::OpenPopup(_impl->popup);
        _impl->pending = false;
    }
    if (!ImGui::IsPopupOpen(_impl->popup, ImGuiPopupFlags_None))
    {
        ImGui::PopID();
        close();
        return;
    }

    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoSavedSettings;
    if (_impl->busy)
    {
        flags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
    }
    if (_impl->width > 0 && _impl->height > 0)
    {
        const auto width = std::min(float(_impl->width), viewport->WorkSize.x * 0.95f);
        const auto height = std::min(float(_impl->height), viewport->WorkSize.y * 0.95f);
        ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Appearing);
    }
    else
    {
        flags |= ImGuiWindowFlags_AlwaysAutoResize;
    }

    bool visible = true;
    // The native modal covers the viewport and prevents interaction with
    // underlying ImGui windows. The application input loop honors it too.
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.0f, 0.0f, 0.0f, 0.52f));
    if (ImGui::BeginPopupModal(label.c_str(), _impl->busy ? nullptr : &visible, flags))
    {
        const auto focusFlags = ImGuiFocusedFlags_RootAndChildWindows | ImGuiFocusedFlags_NoPopupHierarchy;
        const bool escape = !_impl->busy && ImGui::IsWindowFocused(focusFlags) &&
            ImGui::IsKeyPressed(ImGuiKey_Escape, false);
        if (escape)
        {
            close();
        }
        else
        {
            const bool busy = _impl->busy;
            if (busy)
            {
                ImGui::TextUnformatted("Working...");
            }
            ImGui::BeginDisabled(busy);
            try
            {
                if (content)
                {
                    content();
                }
            }
            catch (...)
            {
                ImGui::EndDisabled();
                ImGui::EndPopup();
                ImGui::PopStyleColor();
                ImGui::PopID();
                throw;
            }
            ImGui::EndDisabled();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor();
    ImGui::PopID();
    if (!visible)
    {
        close();
    }
}

bool ModalDialog::blocksInput()
{
    return ImGui::GetCurrentContext() && ImGui::GetTopMostPopupModal();
}

}
