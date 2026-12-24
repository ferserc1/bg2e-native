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

#include "PrefabGeometry.hpp"

#include <bg2e/geo/modifiers.hpp>
#include <bg2e/json/NodeReader.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bg2e::db::detail {
namespace {

static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
constexpr std::string_view Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr auto Digits = []
{
    std::array<int, 256> table{};
    table.fill(-1);
    for (size_t i = 0; i < Alphabet.size(); ++i)
    {
        table[static_cast<unsigned char>(Alphabet[i])] = static_cast<int>(i);
    }
    return table;
}();

constexpr size_t MaxCount = std::numeric_limits<uint32_t>::max();
constexpr size_t Batch = 4096;

struct Work {
    std::string_view id;
    std::string& error;
    const GeometryProgress& progress;
    size_t part = 0;
    std::string_view phase = "buffers";

    bool advance(size_t done, size_t total) const
    {
        return !progress || progress(part, phase, done, total);
    }

    GeometryResult fail(std::string_view reason) const
    {
        error = "Drawable '" + std::string(id) + "', submesh " + std::to_string(part) +
            ", " + std::string(phase) + ": " + std::string(reason);
        return GeometryResult::Failed;
    }
};

// Feed bytes least significant first, then consume Base64 sextets most
// significant first. Neither direction relies on host byte order or GLM layout.
template <class Getter>
GeometryResult encodeWords(Work& work, size_t count, Getter get, json::JsonObject& buffers)
{
    std::string text;
    if (count > (text.max_size() / 4 * 3) / 4)
    {
        return work.fail("Base64 output too large");
    }
    text.reserve((count * 4 + 2) / 3 * 4);
    uint32_t bits = 0;
    unsigned pending = 0;
    for (size_t i = 0; i < count; ++i)
    {
        if (i % Batch == 0 && !work.advance(i, count))
        {
            return GeometryResult::Cancelled;
        }
        const auto value = get(i);
        if constexpr (std::is_floating_point_v<decltype(value)>)
        {
            if (!std::isfinite(value))
            {
                return work.fail("non-finite value");
            }
        }
        const auto word = std::bit_cast<uint32_t>(value);
        for (unsigned shift = 0; shift < 32; shift += 8)
        {
            bits = (bits << 8) | ((word >> shift) & 255u);
            pending += 8;
            while (pending >= 6)
            {
                pending -= 6;
                text += Alphabet[(bits >> pending) & 63u];
            }
        }
    }
    if (pending)
    {
        text += Alphabet[(bits << (6 - pending)) & 63u];
        text.append(pending == 2 ? 2 : 1, '=');
    }
    auto encoded = std::make_shared<json::JsonNode>();
    encoded->setValue(std::move(text));
    buffers.emplace(work.phase, std::move(encoded));
    return work.advance(count, count) ? GeometryResult::Success : GeometryResult::Cancelled;
}

GeometryResult encodePart(Work& work, const geo::Mesh& mesh, json::JsonList& result)
{
    const auto [first, count] = mesh.submeshes[work.part];
    work.phase = "index";
    if (!count || count % 3 || first > mesh.indices.size() || count > mesh.indices.size() - first)
    {
        return work.fail("invalid triangle range");
    }
    std::unordered_map<uint32_t, uint32_t> local;
    std::vector<uint32_t> source;
    std::vector<uint32_t> indices;
    work.phase = "remap";
    indices.reserve(count);
    for (size_t i = 0; i < count; ++i)
    {
        if (i % Batch == 0 && !work.advance(i, count))
        {
            return GeometryResult::Cancelled;
        }
        const auto index = mesh.indices[first + i];
        if (index >= mesh.vertices.size())
        {
            work.phase = "index";
            return work.fail("source vertex out of range");
        }
        const auto [entry, inserted] = local.try_emplace(index, static_cast<uint32_t>(source.size()));
        if (inserted)
        {
            source.push_back(index);
        }
        indices.push_back(entry->second);
    }
    if (!work.advance(count, count))
    {
        return GeometryResult::Cancelled;
    }

    json::JsonObject buffers;
    const auto attribute = [&](const char* name, auto member)
    {
        work.phase = name;
        const size_t width = (mesh.vertices[source.front()].*member).length();
        if (source.size() > std::numeric_limits<size_t>::max() / width)
        {
            return work.fail("attribute too large");
        }
        return encodeWords(work, source.size() * width, [&](size_t i)
        {
            return (mesh.vertices[source[i / width]].*member)[static_cast<int>(i % width)];
        }, buffers);
    };
    auto status = attribute("vertex", &geo::Vertex::position);
    if (status == GeometryResult::Success)
    {
        status = attribute("normal", &geo::Vertex::normal);
    }
    if (status == GeometryResult::Success)
    {
        status = attribute("texCoord0", &geo::Vertex::texCoord0);
    }
    if (status == GeometryResult::Success)
    {
        status = attribute("texCoord1", &geo::Vertex::texCoord1);
    }
    if (status == GeometryResult::Success)
    {
        work.phase = "index";
        status = encodeWords(work, indices.size(), [&](size_t i)
        {
            return indices[i];
        }, buffers);
    }
    if (status == GeometryResult::Success)
    {
        result.push_back(json::JSON(json::JsonObject{{"buffers", json::JSON(std::move(buffers))}}));
    }
    return status;
}

struct Buffer {
    const char* name;
    size_t width;
    std::string_view text{};
    size_t count = 0;
};

GeometryResult inspectBuffer(Work& work, const json::ObjectReader& buffers, Buffer& buffer)
{
    work.phase = buffer.name;
    const auto node = buffers.getNode(buffer.name);
    if (!node || !node->isString())
    {
        return work.fail("expected Base64 string");
    }
    const std::string_view text = node->stringValue();
    if (text.empty() || text.size() % 4)
    {
        return work.fail("invalid Base64 length");
    }
    const size_t padding = text.ends_with("==") ? 2 : text.ends_with('=') ? 1 : 0;
    const size_t bytes = text.size() / 4 * 3 - padding;
    if (bytes % (4 * buffer.width))
    {
        return work.fail("incomplete buffer element");
    }
    buffer.count = bytes / (4 * buffer.width);
    buffer.text = text.substr(0, text.size() - padding);
    return GeometryResult::Success;
}

template <class Setter>
GeometryResult decodeWords(Work& work, const Buffer& buffer, Setter put)
{
    work.phase = buffer.name;
    const size_t count = buffer.count * buffer.width;
    uint32_t bits = 0;
    unsigned pending = 0;
    size_t cursor = 0;
    for (size_t i = 0; i < count; ++i)
    {
        if (i % Batch == 0 && !work.advance(i, count))
        {
            return GeometryResult::Cancelled;
        }
        uint32_t word = 0;
        for (unsigned shift = 0; shift < 32; shift += 8)
        {
            while (pending < 8)
            {
                if (cursor >= buffer.text.size())
                {
                    return work.fail("truncated Base64 data");
                }
                const int digit = Digits[static_cast<unsigned char>(buffer.text[cursor++])];
                if (digit < 0)
                {
                    return work.fail("invalid Base64 character or misplaced padding");
                }
                bits = (bits << 6) | static_cast<uint32_t>(digit);
                pending += 6;
            }
            pending -= 8;
            word |= ((bits >> pending) & 255u) << shift;
        }
        if (!put(i, word))
        {
            return GeometryResult::Failed;
        }
    }
    if (cursor != buffer.text.size() || (bits & ((1u << pending) - 1u)))
    {
        return work.fail("invalid Base64 padding bits");
    }
    return work.advance(count, count) ? GeometryResult::Success : GeometryResult::Cancelled;
}

GeometryResult decodePart(Work& work, const json::ObjectReader& part, geo::Mesh& mesh)
{
    work.phase = "buffers";
    const auto buffers = part.getObject("buffers");
    if (!buffers)
    {
        return work.fail("expected an object");
    }
    Buffer fields[] = {{"vertex", 3}, {"normal", 3}, {"texCoord0", 2}, {"texCoord1", 2}, {"index", 1}};
    auto& [positions, normals, uv0, uv1, indices] = fields;
    const auto& object = buffers->node()->objectValue();
    for (const auto& entry : object)
    {
        const auto& key = entry.first;
        if (std::none_of(std::begin(fields), std::end(fields), [&](const Buffer& field)
        {
            return key == field.name;
        }))
        {
            work.phase = key;
            return work.fail("unsupported buffer");
        }
    }
    for (auto& field : fields)
    {
        if (&field == &uv1 && !object.contains(field.name))
        {
            continue;
        }
        if (inspectBuffer(work, *buffers, field) != GeometryResult::Success)
        {
            return GeometryResult::Failed;
        }
        if (&field != &indices && field.count != positions.count)
        {
            return work.fail("attribute count differs from vertex count");
        }
    }
    const size_t first = mesh.indices.size();
    const size_t base = mesh.vertices.size();
    if (indices.count % 3 || indices.count > MaxCount - first ||
        indices.count > mesh.indices.max_size() - first)
    {
        return work.fail("invalid triangle count or index buffer too large");
    }
    if (positions.count > MaxCount - base || positions.count > mesh.vertices.max_size() - base)
    {
        work.phase = positions.name;
        return work.fail("vertex buffer too large");
    }

    mesh.indices.resize(first + indices.count);
    auto status = decodeWords(work, indices, [&](size_t i, uint32_t index)
    {
        if (index >= positions.count)
        {
            work.fail("local vertex out of range");
            return false;
        }
        mesh.indices[first + i] = static_cast<uint32_t>(base + index);
        return true;
    });
    if (status != GeometryResult::Success)
    {
        return status;
    }
    work.phase = positions.name;
    mesh.vertices.resize(base + positions.count);
    const auto attribute = [&](const Buffer& field, auto member)
    {
        return decodeWords(work, field, [&](size_t i, uint32_t word)
        {
            const float value = std::bit_cast<float>(word);
            if (!std::isfinite(value))
            {
                work.fail("non-finite value");
                return false;
            }
            auto& vertex = mesh.vertices[base + i / field.width];
            (vertex.*member)[static_cast<int>(i % field.width)] = value;
            return true;
        });
    };
    status = attribute(positions, &geo::Vertex::position);
    if (status == GeometryResult::Success)
    {
        status = attribute(normals, &geo::Vertex::normal);
    }
    if (status == GeometryResult::Success)
    {
        status = attribute(uv0, &geo::Vertex::texCoord0);
    }
    if (status == GeometryResult::Success && uv1.count)
    {
        status = attribute(uv1, &geo::Vertex::texCoord1);
    }
    if (status != GeometryResult::Success)
    {
        return status;
    }
    if (!uv1.count)
    {
        for (size_t i = base; i < mesh.vertices.size(); ++i)
        {
            mesh.vertices[i].texCoord1 = mesh.vertices[i].texCoord0;
        }
    }
    mesh.submeshes.push_back({static_cast<uint32_t>(first), static_cast<uint32_t>(indices.count)});
    return GeometryResult::Success;
}

template <class Process>
GeometryResult processParts(Work& work, size_t count, Process process)
{
    work.error.clear();
    if (!count)
    {
        return work.fail("expected at least one submesh");
    }
    try
    {
        for (size_t i = 0; i < count; ++i)
        {
            work.part = i;
            const auto status = process(i);
            if (status != GeometryResult::Success)
            {
                return status;
            }
        }
    }
    catch (const std::length_error&)
    {
        return work.fail("buffer exceeds container capacity");
    }
    catch (const std::bad_alloc&)
    {
        return work.fail("insufficient memory for geometry");
    }
    return GeometryResult::Success;
}

}

GeometryResult encodePrefabGeometry(std::string_view id, const geo::Mesh& mesh,
    json::JsonList& submeshes, std::string& error, const GeometryProgress& progress)
{
    Work work{id, error, progress};
    json::JsonList result;
    size_t indexCount = 0;
    const auto status = processParts(work, mesh.submeshes.size(), [&](size_t i)
    {
        const auto count = mesh.submeshes[i].indexCount;
        if (count > MaxCount - indexCount)
        {
            work.phase = "index";
            return work.fail("combined index buffer too large");
        }
        indexCount += count;
        return encodePart(work, mesh, result);
    });
    if (status == GeometryResult::Success)
    {
        submeshes = std::move(result);
    }
    return status;
}

GeometryResult decodePrefabGeometry(std::string_view id, const json::JsonList& submeshes,
    geo::Mesh& mesh, std::string& error, const GeometryProgress& progress)
{
    Work work{id, error, progress};
    geo::Mesh result;
    const auto status = processParts(work, submeshes.size(), [&](size_t i)
    {
        return decodePart(work, json::ObjectReader(submeshes[i]), result);
    });
    if (status != GeometryResult::Success)
    {
        return status;
    }
    work.phase = "tangents";
    if (!work.advance(0, 1))
    {
        return GeometryResult::Cancelled;
    }
    geo::GenTangentsModifier<geo::Mesh> generator(&result);
    generator.apply();
    if (!work.advance(1, 1))
    {
        return GeometryResult::Cancelled;
    }
    mesh = std::move(result);
    return GeometryResult::Success;
}

}
