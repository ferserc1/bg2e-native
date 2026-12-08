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

#include "ModelDependencies.hpp"

#include <bg2e/db/mesh_bg2.hpp>
#include <bg2e/db/mesh_obj.hpp>
#include <cgltf.h>

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string_view>

namespace bg2e::db::detail {

namespace fs = std::filesystem;

std::string lowercaseExtension(const fs::path& file)
{
    auto extension = file.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return extension;
}

bool hasModelDependencyReader(const std::string& extension)
{
    return extension == ".bg2" || extension == ".vwglb" || extension == ".obj" ||
        extension == ".gltf" || extension == ".glb";
}

std::set<fs::path> readModelFiles(const fs::path& model, std::vector<std::string>* warnings)
{
    std::set<fs::path> files;
    const auto extension = lowercaseExtension(model);
    const auto add = [&](const fs::path& path)
    {
        const auto dependency = model.parent_path() / path;
        files.insert(warnings ? dependency : dependency.lexically_normal());
    };
    if (extension == ".bg2" || extension == ".vwglb")
    {
        for (const auto& texture : meshTexturePaths(model))
        {
            add(texture);
        }
    }
    else if (extension == ".obj")
    {
        const auto parsed = readObj(model);
        for (const auto& source : parsed->sourcePaths)
        {
            add(source);
        }
        for (const auto& material : parsed->materials)
        {
            for (const auto& texture : {material.albedoTexture(), material.metalnessTexture(),
                material.roughnessTexture(), material.normalTexture(), material.aoTexture(),
                material.lightEmissionTexture()})
            {
                if (texture && texture->type() == base::Texture::TypeFilesystem &&
                    !texture->imageFilePath().empty())
                {
                    add(texture->imageFilePath());
                }
            }
        }
    }
    else if (extension == ".gltf" || extension == ".glb")
    {
        cgltf_options options{};
        cgltf_data* raw = nullptr;
        const auto status = cgltf_parse_file(&options, model.string().c_str(), &raw);
        const std::unique_ptr<cgltf_data, decltype(&cgltf_free)> parsed(raw, &cgltf_free);
        if (status != cgltf_result_success)
        {
            throw std::runtime_error(std::string(warnings ? "Cannot inspect glTF dependencies: " :
                "Cannot inspect model dependencies: ") + model.string());
        }
        const auto addUri = [&](const char* uri)
        {
            if (!uri || std::string_view(uri).starts_with("data:"))
            {
                return;
            }
            std::string path(uri);
            if (warnings && path.find(':') != std::string::npos)
            {
                warnings->push_back("Unsupported glTF dependency URI: " + path);
                return;
            }
            path.resize(cgltf_decode_uri(path.data()));
            if (!warnings && (fs::path(path).has_root_path() || path.find(':') != std::string::npos))
            {
                throw std::runtime_error("Cannot relocate glTF dependency URI: " + path);
            }
            add(path);
        };
        for (cgltf_size i = 0; i < parsed->buffers_count; ++i)
        {
            addUri(parsed->buffers[i].uri);
        }
        for (cgltf_size i = 0; i < parsed->images_count; ++i)
        {
            addUri(parsed->images[i].uri);
        }
    }
    return files;
}

} // namespace detail
