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
#include <bg2e/utils/MaterialModifierDraft.hpp>
#include <bg2e/app/FileDialog.hpp>

#include "MaterialControls.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <type_traits>
#include <utility>

namespace bg2e::ui {
namespace {
namespace fs = std::filesystem;
using Draft = utils::MaterialModifierDraft;

void excludeMeshAmbientOcclusion(Draft& draft)
{
    draft.setIncluded("ambientOcclussion", false);
    draft.setIncluded("ambientOcclussionUV", false);
    draft.setIncluded("ambientOcclussionScale", false);
    draft.setIncluded("ambientOcclussionChannel", false);
}

bool imageFile(const fs::path& path)
{
    static const std::set<std::string> extensions{".jpg", ".jpeg", ".png", ".bmp", ".webp", ".tga", ".hdr"};
    auto extension = path.extension().string();
    for (auto& ch : extension)
    {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return extensions.contains(extension);
}

std::vector<fs::path> libraryTextures(const fs::path& root)
{
    std::vector<fs::path> files;
    const auto canonicalRoot = fs::canonical(root);
    for (const auto& entry : fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied))
    {
        if (imageFile(entry.path()) && entry.is_regular_file())
        {
            const auto relative = fs::canonical(entry.path()).lexically_relative(canonicalRoot);
            if (!relative.empty() && !relative.has_root_path() && *relative.begin() != "..")
            {
                files.push_back(entry.path());
            }
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

}

struct LibraryMaterialEditor::Impl {
    std::shared_ptr<db::LibraryEditSession> session;
    lib::NodeHandle target;
    Capture capture;
    std::optional<Draft> draft;
    std::vector<fs::path> textures;
    std::string error;
    bool dirty = false;

    fs::path resourceRoot() const
    {
        const auto& file = session->path();
        return file.parent_path() / file.stem();
    }

    void reset(const lib::MaterialNode& node)
    {
        draft.emplace(node.materialModifier());
        for (const auto& field : Draft::fields())
        {
            if (const auto* ref = node.textureReference(field.name); ref && ref->status() == lib::ResourceStatus::Broken)
            {
                draft->setIncluded(field.name, true);
            }
        }
        excludeMeshAmbientOcclusion(*draft);
        dirty = false;
        error.clear();
    }

    bool textureValue(std::string& value, const lib::ResourceReference* reference)
    {
        const auto root = resourceRoot();
        const fs::path file = value;
        const auto relative = file.lexically_relative(root);
        ImGui::TextWrapped("%s", value.empty() ? "No texture" :
            ((!relative.empty() && *relative.begin() != "..") ? relative.generic_string().c_str() : value.c_str()));
        if (value.empty() && reference && reference->status() == lib::ResourceStatus::Broken)
        {
            ImGui::TextWrapped("Missing: %s", reference->path().generic_string().c_str());
        }
        else if (!value.empty() && lib::ResourceReference(file).status() == lib::ResourceStatus::Broken)
        {
            ImGui::TextUnformatted("Missing texture");
        }
        if (ImGui::SmallButton("Library Textures"))
        {
            textures = libraryTextures(root);
            ImGui::OpenPopup("##textures");
        }
        bool changed = false;
        if (ImGui::BeginPopup("##textures"))
        {
            if (textures.empty())
            {
                ImGui::TextUnformatted("No images in this library.");
            }
            for (const auto& texture : textures)
            {
                const auto label = texture.lexically_relative(root).generic_string();
                if (ImGui::Selectable(label.c_str()))
                {
                    value = texture.string();
                    changed = true;
                }
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Browse"))
        {
            const auto path = app::FileDialog::getOpenFilePath(app::FileDialog::imageFilters);
            if (!path.empty())
            {
                value = path.string();
                changed = true;
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear"))
        {
            value.clear();
            changed = true;
        }
        return changed;
    }

    template <typename T, typename Control>
    void drawField(std::string_view key, const char* label, Control control)
    {
        const auto* value = draft->value(key);
        if (!value)
        {
            return;
        }

        ImGui::PushID(key.data(), key.data() + key.size());
        bool included = draft->includes(key);
        if (ImGui::Checkbox("##included", &included))
        {
            draft->setIncluded(key, included);
            dirty = true;
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Include this property in the modifier");
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!included);
        try
        {
            auto edited = std::get<T>(*value);
            if (control(label, edited) && draft->setValue(key, std::move(edited)))
            {
                dirty = true;
            }
        }
        catch (const std::exception& failure)
        {
            error = failure.what();
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }

    void drawTexture(const detail::MaterialTextureControls& group, const lib::MaterialNode& node)
    {
        ImGui::PushID(static_cast<int>(group.slot));
        detail::drawMaterialTextureGroup(group.label, [&]
        {
            drawField<std::string>(group.sourceKey, "Source", [&](const char* label, std::string& value)
            {
                ImGui::TextUnformatted(label);
                return textureValue(value, node.textureReference(group.sourceKey));
            });

            const std::string prefix = group.prefix;
            const auto indexControl = [](auto combo)
            {
                return [combo](const char* label, uint32_t& value)
                {
                    int selected = static_cast<int>(value);
                    if (combo(label, selected))
                    {
                        value = static_cast<uint32_t>(selected);
                        return true;
                    }
                    return false;
                };
            };
            drawField<uint32_t>(prefix + "UV", "UV", indexControl(detail::materialUV));
            drawField<glm::vec2>(prefix + "Scale", "Scale", detail::materialScale);
            if (group.channel)
            {
                drawField<uint32_t>(prefix + "Channel", "Channel", indexControl(detail::materialChannel));
            }
            if (group.invert)
            {
                drawField<bool>(prefix + "Invert", "Invert", detail::materialBoolean);
            }
        });
        ImGui::PopID();
    }

};

LibraryMaterialEditor::LibraryMaterialEditor() : _impl(std::make_unique<Impl>())
{
}

LibraryMaterialEditor::~LibraryMaterialEditor() = default;

void LibraryMaterialEditor::setTarget(std::shared_ptr<db::LibraryEditSession> session, lib::NodeHandle material)
{
    const auto* node = dynamic_cast<const lib::MaterialNode*>(material.get());
    if (_impl->session == session && _impl->target.get() == node && bool(_impl->draft) == bool(node))
    {
        return;
    }
    _impl->session = std::move(session);
    _impl->target = std::move(material);
    _impl->draft.reset();
    _impl->error.clear();
    if (_impl->session && node)
    {
        _impl->reset(*node);
    }
}

void LibraryMaterialEditor::onGetMaterial(Capture capture)
{
    _impl->capture = std::move(capture);
}

bool LibraryMaterialEditor::hasPendingChanges() const
{
    return _impl->dirty;
}

utils::MaterialModifier LibraryMaterialEditor::newMaterialModifier() const
{
    const auto material = _impl->capture ? _impl->capture() : std::nullopt;
    auto draft = material ? Draft(*material) : Draft{};
    excludeMeshAmbientOcclusion(draft);
    return draft.modifier();
}

void LibraryMaterialEditor::draw()
{
    const auto* node = dynamic_cast<const lib::MaterialNode*>(_impl->target.get());
    if (!node || !_impl->session || !_impl->draft)
    {
        return;
    }
    ImGui::PushID(this);
    const auto footerHeight = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeightWithSpacing();
    if (ImGui::BeginChild("##material-controls", ImVec2(0, -footerHeight),
            ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened))
    {
        try
        {
            const auto source = _impl->capture ? _impl->capture() : std::nullopt;
            if (source && ImGui::Button("Get Material"))
            {
                _impl->draft.emplace(*source);
                excludeMeshAmbientOcclusion(*_impl->draft);
                _impl->dirty = true;
                _impl->error.clear();
            }
            detail::drawMaterialControls(
                [this](const char* label, const char* key, auto getter, auto control)
                {
                    using Value = std::remove_cvref_t<std::invoke_result_t<decltype(getter),
                        const base::MaterialAttributes&>>;
                    _impl->drawField<Value>(key, label, control);
                },
                [this, node](const detail::MaterialTextureControls& group)
                {
                    if (group.slot != bg2e::draw::TextureSlot::AmbientOcclusion)
                    {
                        _impl->drawTexture(group, *node);
                    }
                },
                [] {});
        }
        catch (const std::exception& error)
        {
            _impl->error = error.what();
        }
    }
    ImGui::EndChild();

    if (_impl->error.empty())
    {
        ImGui::TextUnformatted(_impl->dirty ? "Apply to save changes" : "No unapplied changes");
    }
    else
    {
        ImGui::TextUnformatted(_impl->dirty ? "Unapplied changes (see details)" : "Warnings (see details)");
        ImGui::SetItemTooltip("%s", _impl->error.c_str());
    }

    ImGui::BeginDisabled(!_impl->dirty);
    const bool apply = ImGui::Button("Apply");
    ImGui::SetItemTooltip("Apply changes and save them to the library.");
    ImGui::SameLine();
    const bool revert = ImGui::Button("Revert");
    ImGui::EndDisabled();
    try
    {
        if (apply)
        {
            const auto result = _impl->session->updateMaterial(_impl->target, _impl->draft->modifier());
            for (const auto& field : Draft::fields())
            {
                if (field.type == Draft::FieldType::Texture && _impl->draft->includes(field.name))
                {
                    const auto* ref = node->textureReference(field.name);
                    _impl->draft->setValue(field.name, ref ? ref->resolvedPath().string() : std::string{});
                }
            }
            _impl->dirty = false;
            _impl->error.clear();
            for (const auto& warning : result.warnings)
            {
                _impl->error += warning.message + "\n";
            }
        }
        if (revert)
        {
            _impl->reset(*node);
        }
    }
    catch (const std::exception& error)
    {
        _impl->error = error.what();
    }
    ImGui::PopID();
}

}
