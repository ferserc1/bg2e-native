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

#include <bg2e/db/prefab.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/math/glm.hpp>

#include <bg2e/db/PrefabGeometry.hpp>

#include <iostream>
#include <limits>
#include <optional>
#include <vector>

namespace {
using namespace bg2e;
using db::detail::decodePrefabGeometry;
using db::detail::encodePrefabGeometry;
using Result = db::detail::GeometryResult;

bool fixture(const char* path, std::string& error)
{
    const json::ObjectReader root(db::readPrefabDocument(path, error));
    const auto index = root.getObject("drawables");
    if (!index)
    {
        return false;
    }
    for (const auto* key : {"mesh-1", "mesh-2"})
    {
        const auto drawable = index->getObject(key);
        const auto parts = drawable ? drawable->getArray("submeshes") : std::nullopt;
        geo::Mesh mesh;
        if (!parts || decodePrefabGeometry(key, parts->node()->listValue(), mesh, error) != Result::Success ||
            mesh.vertices.size() != 3 || mesh.indices != std::vector<uint32_t>{0, 1, 2})
        {
            return false;
        }
        const float scale = std::string_view(key) == "mesh-1" ? 1.0f : 0.5f;
        for (size_t i = 0; i < 3; ++i)
        {
            const glm::vec2 uv(i == 1 ? 1 : 0, i == 2 ? 1 : 0);
            const auto& v = mesh.vertices[i];
            if (v.position != glm::vec3(uv, 0) || v.normal != glm::vec3(0, 0, 1) ||
                v.texCoord0 != uv || v.texCoord1 != uv * scale || v.tangent != glm::vec3(1, 0, 0))
            {
                return false;
            }
        }
    }
    return true;
}

bool roundTrip(std::string& error)
{
    geo::Mesh source;
    for (const glm::vec2 uv : {glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1)})
    {
        source.vertices.push_back({glm::vec3(uv, -2.5f), glm::vec3(0, 0, 1), uv, uv * 0.5f, glm::vec3(0)});
    }
    source.indices = {0, 1, 2, 2, 3, 0, 3, 0, 1};
    source.submeshes = {{0, 6}, {6, 3}};
    json::JsonList parts;
    if (encodePrefabGeometry("quad", source, parts, error) != Result::Success || parts.size() != 2)
    {
        return false;
    }
    const auto first = json::ObjectReader(parts[0]).getObject("buffers");
    if (!first || first->getString("index") != "AAAAAAEAAAACAAAAAgAAAAMAAAAAAAAA" ||
        first->getString("texCoord0") != "AAAAAAAAAAAAAIA/AAAAAAAAgD8AAIA/AAAAAAAAgD8=")
    {
        return false;
    }
    geo::Mesh output;
    if (decodePrefabGeometry("quad", parts, output, error) != Result::Success ||
        output.vertices.size() != 7 || output.submeshes.size() != 2 ||
        output.submeshes[1].firstIndex != 6 || output.submeshes[1].indexCount != 3 ||
        output.indices != std::vector<uint32_t>{0, 1, 2, 2, 3, 0, 4, 5, 6})
    {
        return false;
    }
    for (size_t i = 0; i < output.indices.size(); ++i)
    {
        const auto& a = source.vertices[source.indices[i]];
        const auto& b = output.vertices[output.indices[i]];
        if (a.position != b.position || a.normal != b.normal || a.texCoord0 != b.texCoord0 ||
            a.texCoord1 != b.texCoord1 || b.tangent != glm::vec3(1, 0, 0))
        {
            return false;
        }
    }

    // Five UV pairs use two padding characters, four pairs use one.
    auto five = source;
    five.vertices.push_back({glm::vec3(2, 2, 0), glm::vec3(0, 0, 1), glm::vec2(2), glm::vec2(1), glm::vec3(0)});
    five.indices = {0, 1, 2, 2, 3, 4};
    five.submeshes = {{0, 6}};
    json::JsonList padded;
    if (encodePrefabGeometry("five", five, padded, error) != Result::Success || padded.size() != 1)
    {
        return false;
    }
    const auto buffers = json::ObjectReader(padded.front()).getObject("buffers");
    if (!buffers || buffers->getString("texCoord0") != "AAAAAAAAAAAAAIA/AAAAAAAAgD8AAIA/AAAAAAAAgD8AAABAAAAAQA==" ||
        decodePrefabGeometry("five", padded, output, error) != Result::Success || output.vertices.size() != 5 ||
        output.vertices.back().texCoord0 != glm::vec2(2))
    {
        return false;
    }

    const auto stop = [](size_t part, std::string_view phase, size_t, size_t)
    {
        return part != 1 || phase != "normal";
    };
    const auto original = parts.front();
    output.indices = {123};
    if (encodePrefabGeometry("quad", source, parts, error, stop) != Result::Cancelled ||
        parts.front() != original || decodePrefabGeometry("quad", parts, output, error, stop) != Result::Cancelled ||
        !error.empty() || output.indices != std::vector<uint32_t>{123})
    {
        return false;
    }

    const auto reject = [&](size_t part, const char* field, const char* text)
    {
        auto& buffers = parts[part]->objectValue().at("buffers")->objectValue();
        const auto old = buffers[field];
        buffers[field] = json::JSON(text);
        const auto result = decodePrefabGeometry("quad", parts, output, error);
        if (old)
        {
            buffers[field] = old;
        }
        else
        {
            buffers.erase(field);
        }
        return result == Result::Failed && output.indices == std::vector<uint32_t>{123} &&
            error.find("quad") != std::string::npos && error.find(field) != std::string::npos &&
            error.find("submesh " + std::to_string(part)) != std::string::npos;
    };
    if (!reject(1, "index", "AAAAAAEAAAADAAAA") || !reject(1, "index", "AAAAAAEAAAA=") ||
        !reject(1, "index", "AAAAAAEAAAACAAA!") || !reject(1, "index", "AA=A") ||
        !reject(1, "normal", "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAMB/") ||
        !reject(1, "normal", "AAAAAAEAAAACAAAA") || !reject(1, "vertex", "AA") ||
        !reject(1, "texCoord2", "AAAA") || !reject(1, "texCoord0", "AAAA") ||
        !reject(0, "texCoord0", "AAAAAAAAAAAAAIA/AAAAAAAAgD8AAIA/AAAAAAAAgD9="))
    {
        return false;
    }
    source.indices.back() = 99;
    if (encodePrefabGeometry("quad", source, parts, error) != Result::Failed || parts.front() != original)
    {
        return false;
    }
    source.indices.back() = 1;
    source.vertices[0].normal.x = std::numeric_limits<float>::infinity();
    return encodePrefabGeometry("quad", source, parts, error) == Result::Failed && parts.front() == original &&
        decodePrefabGeometry("quad", parts, output, error) == Result::Success && error.empty();
}

}

int main(int argc, char** argv)
{
    std::string error;
    if (argc != 2 || !fixture(argv[1], error) || !roundTrip(error))
    {
        std::cerr << "Prefab geometry check failed. Expected the Triangles fixture directory. " << error << '\n';
        return 1;
    }
    std::cout << "Prefab geometry checks passed.\n";
    return 0;
}
