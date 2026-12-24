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

#include <bg2e/db/detail/PrefabOperation.hpp>
#include "PrefabPackage.hpp"
#include "PrefabPaths.hpp"

#include <bg2e/db/image.hpp>
#include <bg2e/gpu/Image.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/utils/utils.hpp>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
#include <set>
#include <system_error>
#include <utility>

namespace bg2e::db {
namespace fs = std::filesystem;
namespace detail {
namespace {

using Value = std::shared_ptr<json::JsonNode>;
using Object = json::ObjectReader;

// Visit only schema-defined file fields. User text and arbitrary plugin
// strings must never be treated as paths or rewritten by a string search.
class References {
  public:
    References(PrefabSnapshot& snapshot, SceneSaveReport& report)
        : snapshot(snapshot), report(report)
    {
    }

    bool collect()
    {
        const Object document(snapshot.document);
        const auto index = document.getObject("drawables");
        const auto roots = document.getArray("scene");
        if (!index || !roots || roots->size() != 1)
        {
            return fail("Invalid prefab structure");
        }
        for (const auto& [id, resource] : index->node()->objectValue())
        {
            const Object record(resource);
            const auto parts = record.getArray("submeshes");
            if (id.empty() || !parts || !parts->size() || !record.isUndefined("path"))
            {
                return fail("Invalid embedded drawable: " + id);
            }
            counts[id] = parts->size();
            if (!materials(*parts))
            {
                return false;
            }
        }
        return node(Object(roots->getNode(0)));
    }

    std::map<fs::path, std::vector<Value>> files;
    std::map<std::string, std::vector<Value>> images;

  private:
    PrefabSnapshot& snapshot;
    SceneSaveReport& report;
    std::map<std::string, size_t> counts;
    std::set<std::string> owners;

    bool fail(std::string message)
    {
        report.error = std::move(message);
        return false;
    }

    bool file(const Value& value, bool material = false)
    {
        if (!value || !value->isString() || value->stringValue().empty())
        {
            return fail("Missing prefab file reference");
        }
        const auto& text = value->stringValue();
        fs::path source = text;
        if (material)
        {
            if (const auto it = snapshot.images.find(text); it != snapshot.images.end())
            {
                const auto& texture = it->second.source;
                if (texture && texture->type() == base::Texture::TypeFilesystem && !texture->imageFilePath().empty())
                {
                    source = texture->imageFilePath();
                    if (source.generic_string().starts_with("@library/"))
                    {
                        return fail("Unresolved library texture: " + source.string());
                    }
                    source = fs::absolute(source);
                }
                else
                {
                    images[text].push_back(value);
                    return true;
                }
            }
        }
        if (source.generic_string().starts_with("@library/") || prefabModelFile(source) ||
            source.native().find(fs::path::value_type{}) != fs::path::string_type::npos)
        {
            return fail("Invalid prefab dependency: " + source.string());
        }
        std::error_code ec;
        const auto absolute = (snapshot.base / source).lexically_normal();
        const auto key = fs::canonical(absolute, ec);
        if (ec || !fs::is_regular_file(key, ec) || prefabModelFile(key))
        {
            return fail("Missing or unsupported prefab dependency: " + absolute.string());
        }
        files[key].push_back(value);
        return true;
    }

    bool material(const Object& item)
    {
        const auto attributes = item.getObject("material");
        if (!attributes)
        {
            return item.isUndefined("material") || fail("Invalid prefab material");
        }
        for (const auto* key : {"albedoTexture", "metalnessTexture", "roughnessTexture", "normalTexture",
            "ambientOcclussion", "lightEmissionTexture"})
        {
            if (!attributes->isNullOrUndefined(key) && !file(attributes->getNode(key), true))
            {
                return false;
            }
        }
        return true;
    }

    bool materials(const json::ArrayReader& parts)
    {
        for (size_t i = 0; i < parts.size(); ++i)
        {
            const auto part = parts.getObject(i);
            if (!part)
            {
                return fail("Invalid prefab submesh");
            }
            if (!material(*part))
            {
                return false;
            }
        }
        return true;
    }

    bool fonts(const Object& item)
    {
        const auto list = item.getArray("fonts");
        if (!list)
        {
            return fail("Invalid prefab font list");
        }
        for (const auto& value : list->node()->listValue())
        {
            const Object font(value);
            const auto path = font.getNode("path");
            if (!file(path))
            {
                return false;
            }
            const auto notices = font.getArray("notices");
            if (!notices && !font.isUndefined("notices"))
            {
                return fail("Invalid font notice list");
            }
            if (notices && notices->size())
            {
                for (const auto& notice : notices->node()->listValue())
                {
                    if (!file(notice))
                    {
                        return false;
                    }
                }
                continue;
            }
            const auto directory = (snapshot.base / path->stringValue()).lexically_normal().parent_path();
            json::JsonList adjacent;
            for (const auto* name : {"OFL.txt", "LICENSE", "LICENSE.txt", "LICENSE.md",
                "COPYING", "NOTICE", "NOTICE.txt", "README.md"})
            {
                std::error_code ec;
                const auto source = directory / name;
                if (fs::is_regular_file(source, ec))
                {
                    auto notice = json::JSON(source.generic_string());
                    if (!file(notice))
                    {
                        return false;
                    }
                    adjacent.push_back(std::move(notice));
                }
            }
            if (adjacent.empty())
            {
                report.warnings.push_back("No font notice found for " + path->stringValue());
            }
            value->objectValue()["notices"] = json::JSON(std::move(adjacent));
        }
        return true;
    }

    bool component(const Object& item)
    {
        const auto type = item.getString("type").value_or("");
        if (type == "Drawable" || type == "DrawableInstance" || type == "PrimitiveDrawable")
        {
            const auto parts = item.getArray("submeshes");
            if (!parts || !item.isUndefined("path"))
            {
                return fail("Expected embedded " + type + " without a model path");
            }
            if (type != "PrimitiveDrawable")
            {
                const auto id = item.getString("drawableId").value_or("");
                if (!counts.contains(id) || counts.at(id) != parts->size() ||
                    (type == "Drawable" && !owners.insert(id).second))
                {
                    return fail("Invalid prefab placement for " + id);
                }
            }
            return materials(*parts);
        }
        if (type == "Text")
        {
            return material(item);
        }
        if (type == "Environment")
        {
            for (const auto* key : {"equirectangularTexture", "environmentImage"})
            {
                if (!item.isUndefined(key) && item.getString(key) != "" && !file(item.getNode(key)))
                {
                    return false;
                }
            }
            return true;
        }
        if (type == "TextFonts")
        {
            return fonts(item);
        }
        if (type == "EnvironmentCapture")
        {
            // Output settings are not input assets. Do not copy a capture directory.
            const auto directory = item.getString("directory");
            return (directory && (directory->empty() || portablePrefabPath(*directory))) ||
                fail("EnvironmentCapture requires an empty or package-relative output directory");
        }
        return type == "PlayerController" || componentWithoutFiles(type) ||
            fail("Cannot determine file dependencies for prefab component: " + type);
    }

    bool node(const Object& item)
    {
        const auto components = item.getArray("components");
        const auto children = item.getArray("children");
        if (!components || !children)
        {
            return fail("Incomplete prefab node");
        }
        for (const auto& value : components->node()->listValue())
        {
            if (!component(Object(value)))
            {
                return false;
            }
        }
        for (const auto& child : children->node()->listValue())
        {
            if (!node(Object(child)))
            {
                return false;
            }
        }
        return true;
    }
};

}

PrefabPackage::PrefabPackage(SceneSaveReport& report, scene::SceneProgressCallback progress,
    std::function<bool()> cancelled)
    : _report(report), _progress(std::move(progress)), _cancelled(std::move(cancelled))
{
}

PrefabPackage::~PrefabPackage()
{
    if (!_scratch.empty())
    {
        std::error_code ec;
        fs::remove_all(_scratch, ec);
        if (ec)
        {
            _report.warnings.push_back("Could not clean prefab workspace " + _scratch.string() + ": " + ec.message());
        }
    }
}

bool PrefabPackage::fail(std::string message)
{
    _report.error = std::move(message);
    return false;
}

bool PrefabPackage::checkpoint(const char* label, int completed)
{
    if (_progress)
    {
        _progress(label, completed, 5);
    }
    return !_cancelled || !_cancelled() || fail("Prefab save cancelled");
}

bool PrefabPackage::inventory(const fs::path& directory, Inventory& entries)
{
    std::error_code ec;
    if (!fs::is_directory(fs::symlink_status(directory, ec)) || ec)
    {
        return fail("Unsafe prefab directory: " + directory.string());
    }
    fs::recursive_directory_iterator it(directory, ec), end;
    while (!ec && it != end)
    {
        if (_cancelled && _cancelled())
        {
            return fail("Prefab save cancelled");
        }
        const auto path = it->path();
        const auto status = it->symlink_status(ec);
        if (ec || (!fs::is_regular_file(status) && !fs::is_directory(status)))
        {
            return fail("Unsafe prefab entry: " + path.string());
        }
        const auto size = fs::is_regular_file(status) ? it->file_size(ec) : uintmax_t(-1);
        if (ec)
        {
            break;
        }
        entries[path.lexically_relative(directory)] = {size, it->last_write_time(ec)};
        if (!ec)
        {
            it.increment(ec);
        }
    }
    return !ec || fail("Cannot inspect " + directory.string() + ": " + ec.message());
}

bool PrefabPackage::begin(const fs::path& selection)
{
    _report = {};
    if (!_scratch.empty() || !checkpoint("Capture prefab", 0))
    {
        return false;
    }
    _target = inspectPrefabSaveTarget(selection, _report.error);
    if (_target.destination == PrefabDestination::Invalid ||
        _target.destination == PrefabDestination::UnrelatedContent)
    {
        return fail(_report.error.empty() ? "Unsafe prefab destination" : _report.error);
    }
    _base = _target.path.parent_path();
    if (_target.destination != PrefabDestination::NewDirectory && !inventory(_base, _original))
    {
        return false;
    }
    std::error_code ec;
    const auto parent = _base.parent_path();
    fs::create_directories(parent, ec);
    const auto scratch = parent / (".bg2e-prefab-" + utils::uniqueId());
    if (ec || !fs::create_directory(scratch, ec))
    {
        return fail("Cannot create prefab workspace: " + scratch.string());
    }
    _scratch = scratch;
    _stage = _scratch / "new" / _base.filename();
    if (!fs::create_directories(_stage, ec))
    {
        return fail("Cannot create prefab stage: " + ec.message());
    }
    return true;
}

bool PrefabPackage::prepareImages(PrefabSnapshot& snapshot)
{
    return imageBatches(snapshot, {}).finish();
}

PrefabSteps PrefabPackage::imageBatches(PrefabSnapshot& snapshot, scene::SceneProgressCallback notify)
{
    size_t number = 0;
    if (_scratch.empty() || snapshot.base != _base)
    {
        co_return fail("Invalid prefab snapshot base");
    }
    if (!checkpoint("Prepare prefab images", 1))
    {
        co_return false;
    }
    for (auto& [token, image] : snapshot.images)
    {
        if (_cancelled && _cancelled())
        {
            co_return fail("Prefab save cancelled");
        }
        const auto& settings = image.source;
        if (settings && settings->type() == base::Texture::TypeFilesystem && !settings->imageFilePath().empty())
        {
            continue;
        }
        if (notify)
        {
            notify("Export texture", int(10000.0 * number++ / snapshot.images.size()), 10000);
        }
        co_yield 0;
        const auto name = "image-" + std::to_string(_generated.size() + 1);
        auto& output = _generated[token];
        if (image.pixels)
        {
            const auto format = image.pixels->pixelFormat();
            const bool hdr = format == gpu::PixelFormat::R32G32B32A32_SFLOAT;
            if (image.pixels->imageType() != gpu::ImageType::Image2D ||
                (!hdr && format != gpu::PixelFormat::R8G8B8A8_UNORM))
            {
                co_return fail("Unsupported prefab GPU image: " + token);
            }
            output.path = _scratch / (name + (hdr ? ".hdr" : ".png"));
            const gpu::ImageSubresourceRange range{0, 1, 0, 1};
            image.pixels->readPixels(output.bytes, range, image.pixels->currentLayout(range));
            output.width = image.pixels->size().width;
            output.height = image.pixels->size().height;
            output.hdr = hdr;
            if (output.bytes.empty() ||
                output.bytes.size() != size_t(output.width) * output.height * gpu::pixelFormatBytes(format))
            {
                co_return fail("Invalid prefab readback: " + token);
            }
        }
        else
        {
            std::unique_ptr<base::Image> pixels(settings && settings->proceduralTextureGenerator()
                ? settings->generateImage() : nullptr);
            if (!pixels || !pixels->data() || !pixels->width() || !pixels->height() ||
                !pixels->channels() || pixels->channels() > 4)
            {
                co_return fail("Invalid generated prefab image: " + token);
            }
            output.path = _scratch / (name + ".png");
            output.width = pixels->width();
            output.height = pixels->height();
            output.channels = pixels->channels();
            output.bytes.assign(pixels->data(), pixels->data() + size_t(output.width) * output.height * output.channels);
        }
        image = {};
    }
    co_return true;
}

bool PrefabPackage::stage(PrefabSnapshot& snapshot, const scene::SceneProgressCallback& notify)
{
    if (_scratch.empty() || snapshot.base != _base || _ready)
    {
        return fail("Invalid prefab staging request");
    }
    if (!checkpoint("Encode prefab geometry", 2))
    {
        return false;
    }
    const auto status = encodePrefabSnapshot(snapshot, _report.error,
        [&](size_t, std::string_view, size_t, size_t)
        {
            return !_cancelled || !_cancelled();
        }, notify);
    if (status == GeometryResult::Cancelled)
    {
        return fail("Prefab save cancelled");
    }
    References refs(snapshot, _report);
    if (status != GeometryResult::Success || !refs.collect() || !checkpoint("Copy prefab resources", 3))
    {
        return false;
    }

    std::error_code stageError;
    if (!fs::is_directory(fs::symlink_status(_stage, stageError)) || stageError ||
        !fs::is_empty(_stage, stageError) || stageError)
    {
        return fail("Expected an empty prefab stage");
    }
    size_t copied = 0;
    auto copy = [&](const fs::path& source, fs::path relative, const std::vector<Value>& fields)
    {
        if (_cancelled && _cancelled())
        {
            return fail("Prefab save cancelled");
        }
        if (notify)
        {
            notify("Copy " + relative.generic_string(), int(10000.0 * copied++ /
                (refs.files.size() + refs.images.size())), 10000);
        }
        if (!portablePrefabPath(relative) || prefabModelFile(relative) || *relative.begin() == _target.path.filename())
        {
            return fail("Unsafe prefab path: " + relative.string());
        }
        std::error_code ec;
        fs::create_directories((_stage / relative).parent_path(), ec);
        const auto initial = relative;
        for (size_t i = 2; !ec && fs::exists(_stage / relative, ec); ++i)
        {
            relative = initial.parent_path() / (initial.stem().string() + "-" + std::to_string(i) +
                initial.extension().string());
        }
        const auto target = _stage / relative;
        if (ec || !fs::copy_file(source, target, fs::copy_options::none, ec))
        {
            return fail("Cannot package " + source.string() + ": " + ec.message());
        }
        const auto bytes = fs::file_size(target, ec);
        if (ec || !bytes || fs::file_size(source, ec) != bytes)
        {
            return fail("Incomplete prefab resource: " + target.string());
        }
        for (const auto& field : fields)
        {
            field->setValue(relative.generic_string());
        }
        return true;
    };

    // Preserve the locations of existing resources before assigning names to
    // external sources. Live textures can still refer to the original paths.
    for (bool local : {true, false})
    {
        for (const auto& [source, fields] : refs.files)
        {
            const auto relative = source.lexically_relative(_base);
            if (portablePrefabPath(relative) == local && !copy(source, local ? relative : source.filename(), fields))
            {
                return false;
            }
        }
    }
    for (const auto& [token, fields] : refs.images)
    {
        const auto it = _generated.find(token);
        if (it == _generated.end())
        {
            return fail("Unresolved prefab image: " + token);
        }
        if (_cancelled && _cancelled())
        {
            return fail("Prefab save cancelled");
        }
        auto& image = it->second;
        if (notify)
        {
            notify("Encode " + image.path.filename().string(), int(10000.0 * copied /
                (refs.files.size() + refs.images.size())), 10000);
        }
        if (image.hdr)
        {
            std::vector<float> pixels(image.bytes.size() / sizeof(float));
            std::memcpy(pixels.data(), image.bytes.data(), image.bytes.size());
            saveImage(image.path, pixels.data(), image.width, image.height, image.channels);
        }
        else
        {
            saveImage(image.path, image.bytes.data(), image.width, image.height, image.channels);
        }
        std::vector<uint8_t>().swap(image.bytes);
        if (!copy(image.path, image.path.filename(), fields))
        {
            return false;
        }
    }
    if (notify)
    {
        notify("Write prefab JSON", 10000, 10000);
    }
    const auto document = _stage / _target.path.filename();
    if (fs::exists(document, stageError) || stageError)
    {
        return fail("Prefab document name is reserved: " + document.string());
    }
    if (!writeStagedPrefab(snapshot.document, document, _report.error) ||
        !inventory(_stage, _staged))
    {
        return false;
    }
    const auto fileCount = std::count_if(_staged.begin(), _staged.end(), [](const auto& entry)
    {
        return entry.second.first != uintmax_t(-1);
    });
    if (static_cast<size_t>(fileCount) != refs.files.size() + refs.images.size() + 1)
    {
        return fail("Unexpected files in prefab stage");
    }
    _ready = true;
    return true;
}

bool publishPrefabDirectory(const fs::path& staged, const fs::path& destination,
    bool replacing, fs::path& workspace, std::string& error)
{
    std::error_code ec;
    const auto fail = [&](std::string message)
    {
        error = std::move(message);
        return false;
    };
    // Both names are inside the exclusively created sibling workspace. Never
    // run callbacks between moving the previous package and finishing rollback.
    const auto backup = workspace / "previous" / destination.filename();
    if (replacing)
    {
        if (!fs::create_directory(backup.parent_path(), ec))
        {
            return fail("Cannot reserve prefab backup: " + ec.message());
        }
        fs::rename(destination, backup, ec);
        if (ec)
        {
            return fail("Cannot back up prefab: " + ec.message());
        }
    }
    fs::rename(staged, destination, ec);
    if (ec)
    {
        if (replacing)
        {
            std::error_code restore;
            fs::rename(backup, destination, restore);
            if (restore)
            {
                workspace.clear();
                return fail("Prefab publication failed: " + ec.message() + ". Restore failed: " +
                    restore.message() + ". Recover the original from " + backup.string());
            }
        }
        return fail("Cannot publish prefab: " + ec.message());
    }
    return true;
}

bool PrefabPackage::commit()
{
    return validateCommit() && publishChecked();
}

bool PrefabPackage::validateCommit()
{
    if (!std::exchange(_ready, false))
    {
        return fail("Prefab stage is incomplete");
    }
    if (!checkpoint("Publish prefab", 4))
    {
        return false;
    }
    const auto current = inspectPrefabSaveTarget(_target.path, _report.error);
    const bool replacing = _target.destination != PrefabDestination::NewDirectory;
    Inventory previous, staged;
    if (current.path != _target.path || current.destination != _target.destination ||
        (replacing && (!inventory(_base, previous) || previous != _original)) ||
        !inventory(_stage, staged) || staged != _staged)
    {
        return fail("Prefab destination or staging directory changed before publication: " + _base.string());
    }
    if (_cancelled && _cancelled())
    {
        return fail("Prefab save cancelled");
    }
    std::error_code ec;
    if (replacing)
    {
        _modified = fs::last_write_time(_base, ec);
    }
    if (!ec)
    {
        _stageModified = fs::last_write_time(_stage, ec);
    }
    _checked = !ec;
    return _checked || fail("Cannot check prefab directory");
}

bool PrefabPackage::publishChecked()
{
    const bool replacing = _target.destination != PrefabDestination::NewDirectory;
    std::error_code ec;
    const auto status = fs::symlink_status(_base, ec);
    const auto unchanged = [&](const fs::path& directory, const Inventory& files)
    {
        auto expected = files.find(_target.path.filename());
        const auto file = directory / _target.path.filename();
        std::error_code error;
        return expected != files.end() && fs::is_regular_file(fs::symlink_status(file, error)) && !error &&
            fs::file_size(file, error) == expected->second.first && !error &&
            fs::last_write_time(file, error) == expected->second.second && !error;
    };
    if (!std::exchange(_checked, false) ||
        (_target.destination == PrefabDestination::ExistingPrefab && !unchanged(_base, _original)) ||
        !unchanged(_stage, _staged) ||
        (replacing ? ec || !fs::is_directory(status) || fs::last_write_time(_base, ec) != _modified || ec :
            status.type() != fs::file_type::not_found) ||
        !fs::is_directory(fs::symlink_status(_stage, ec)) || ec || fs::last_write_time(_stage, ec) != _stageModified || ec)
    {
        return fail("Prefab destination changed before publication");
    }
    if (_cancelled && _cancelled())
    {
        return fail("Prefab save cancelled");
    }
    if (!publishPrefabDirectory(_stage, _base, replacing, _scratch, _report.error))
    {
        return false;
    }
    if (_progress)
    {
        try
        {
            _progress("Prefab saved", 5, 5);
        }
        catch (...)
        {
            _report.warnings.push_back("Prefab saved but the final progress callback failed");
        }
    }
    return true;
}

}

bool savePrefab(scene::Node* root, draw::Engine& engine, const fs::path& selection,
    scene::SceneProgressCallback progress, SceneSaveReport& report) noexcept
{
    report = {};
    if (!root)
    {
        report.error = "Missing prefab root";
        return false;
    }
    try
    {
        detail::PrefabOperation operation(*root, engine, selection, std::move(progress));
        const bool saved = operation.finish();
        report = operation.report();
        return saved;
    }
    catch (const std::exception& e)
    {
        report.error = e.what();
    }
    catch (...)
    {
        report.error = "Could not save prefab";
    }
    return false;
}

bool savePrefab(scene::Node* root, draw::Engine& engine, const fs::path& selection,
    scene::SceneProgressCallback progress) noexcept
{
    SceneSaveReport report;
    const bool saved = savePrefab(root, engine, selection, std::move(progress), report);
    for (const auto& warning : report.warnings)
    {
        std::fprintf(stderr, "%s\n", warning.c_str());
    }
    if (!saved)
    {
        std::fprintf(stderr, "%s\n", report.error.c_str());
    }
    return saved;
}

}
